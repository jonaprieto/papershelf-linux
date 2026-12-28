#include "library.h"

#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QRegularExpression>
#include <QUuid>

#include <sqlite3.h>

namespace {

const char *const steps[] = {
    R"sql(
CREATE TABLE documents (id TEXT PRIMARY KEY, first_seen_at TEXT NOT NULL, last_seen_at TEXT NOT NULL,
  content_hash TEXT, byte_count INTEGER, page_count INTEGER, title TEXT, author TEXT,
  document_info TEXT NOT NULL DEFAULT '{}');
CREATE TABLE locations (path TEXT PRIMARY KEY, document_id TEXT NOT NULL REFERENCES documents(id) ON DELETE CASCADE,
  first_seen_at TEXT NOT NULL, last_seen_at TEXT NOT NULL);
CREATE INDEX locations_by_document ON locations(document_id);
CREATE TABLE tags (id INTEGER PRIMARY KEY, name TEXT NOT NULL UNIQUE COLLATE NOCASE);
CREATE TABLE document_tags (document_id TEXT NOT NULL REFERENCES documents(id) ON DELETE CASCADE,
  tag_id INTEGER NOT NULL REFERENCES tags(id) ON DELETE CASCADE, PRIMARY KEY (document_id, tag_id));
CREATE TABLE projects (id INTEGER PRIMARY KEY, name TEXT NOT NULL, created_at TEXT NOT NULL);
CREATE TABLE project_members (project_id INTEGER NOT NULL REFERENCES projects(id) ON DELETE CASCADE,
  document_id TEXT NOT NULL REFERENCES documents(id) ON DELETE CASCADE, added_at TEXT NOT NULL,
  PRIMARY KEY (project_id, document_id));
CREATE TABLE notes (id INTEGER PRIMARY KEY, document_id TEXT NOT NULL REFERENCES documents(id) ON DELETE CASCADE,
  body TEXT NOT NULL, created_at TEXT NOT NULL, updated_at TEXT NOT NULL);
CREATE TABLE extracted_text (document_id TEXT PRIMARY KEY REFERENCES documents(id) ON DELETE CASCADE,
  markdown TEXT NOT NULL, extracted_at TEXT NOT NULL);
CREATE VIRTUAL TABLE extracted_text_fts USING fts5(
  markdown, content='extracted_text', content_rowid='rowid');
CREATE TRIGGER extracted_text_ai AFTER INSERT ON extracted_text BEGIN
  INSERT INTO extracted_text_fts(rowid, markdown) VALUES (new.rowid, new.markdown); END;
CREATE TRIGGER extracted_text_ad AFTER DELETE ON extracted_text BEGIN
  INSERT INTO extracted_text_fts(extracted_text_fts, rowid, markdown) VALUES('delete', old.rowid, old.markdown); END;
CREATE TRIGGER extracted_text_au AFTER UPDATE ON extracted_text BEGIN
  INSERT INTO extracted_text_fts(extracted_text_fts, rowid, markdown) VALUES('delete', old.rowid, old.markdown);
  INSERT INTO extracted_text_fts(rowid, markdown) VALUES (new.rowid, new.markdown); END;
)sql",
    R"sql(
CREATE TABLE spend_ledger (id INTEGER PRIMARY KEY, at TEXT NOT NULL, model TEXT NOT NULL, endpoint TEXT NOT NULL,
  feature TEXT NOT NULL, input_tokens INTEGER NOT NULL, output_tokens INTEGER NOT NULL,
  cached_tokens INTEGER NOT NULL, reasoning_tokens INTEGER NOT NULL, cost TEXT, currency TEXT,
  succeeded INTEGER NOT NULL);
CREATE TABLE dismissed_duplicates (group_id TEXT PRIMARY KEY, dismissed_at TEXT NOT NULL);
)sql",
    R"sql(
CREATE TABLE bibtex_entries (document_id TEXT PRIMARY KEY REFERENCES documents(id) ON DELETE CASCADE,
  entry TEXT NOT NULL, origin TEXT NOT NULL, updated_at TEXT NOT NULL);
)sql", "ALTER TABLE project_members ADD COLUMN section TEXT;",
    R"sql(
CREATE TABLE reading_positions (document_id TEXT PRIMARY KEY REFERENCES documents(id) ON DELETE CASCADE,
  page INTEGER NOT NULL, page_count INTEGER, updated_at TEXT NOT NULL);
)sql",
    R"sql(
CREATE INDEX IF NOT EXISTS document_tags_by_tag ON document_tags(tag_id);
CREATE INDEX IF NOT EXISTS project_members_by_document ON project_members(document_id);
)sql", "ALTER TABLE extracted_text ADD COLUMN format TEXT;",
    R"sql(
CREATE TABLE bookmarks (id INTEGER PRIMARY KEY, document_id TEXT NOT NULL REFERENCES documents(id) ON DELETE CASCADE,
  page INTEGER NOT NULL, label TEXT NOT NULL, created_at TEXT NOT NULL, updated_at TEXT NOT NULL,
  UNIQUE(document_id, page));
CREATE INDEX bookmarks_by_document ON bookmarks(document_id, page, created_at);
)sql",
};

const char *const files = R"sql(
CREATE TABLE IF NOT EXISTS file_facts (path TEXT PRIMARY KEY, root TEXT NOT NULL, byte_count INTEGER NOT NULL,
  modified_ns INTEGER NOT NULL, inode INTEGER NOT NULL, page_count INTEGER NOT NULL, year INTEGER NOT NULL,
  locked INTEGER NOT NULL, unreadable INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS file_moves (id INTEGER PRIMARY KEY, batch INTEGER NOT NULL, source TEXT NOT NULL, target TEXT NOT NULL);
)sql";

QString now() { return QDateTime::currentDateTimeUtc().toString("yyyy-MM-ddTHH:mm:ss.zzzZ"); }

qint64 seconds(const QString &stamp) { return stamp.isEmpty() ? 0 : QDateTime::fromString(stamp, Qt::ISODateWithMs).toSecsSinceEpoch(); }

constexpr qsizetype longestText = 2'000'000;

} // namespace

QString Paper::fileName() const { return path.section('/', -1); }
QString Paper::folder() const { return path.section('/', 0, -2); }

QString Paper::shownTitle() const {
    if (!title.isEmpty())
        return title;
    const QString name = fileName();
    return name.endsWith(".pdf", Qt::CaseInsensitive) ? name.chopped(4) : name;
}

struct Library::Statement {
    Statement(Library &library, const char *sql) : library(library) {
        if (sqlite3_prepare_v2(library.m_db, sql, -1, &handle, nullptr) != SQLITE_OK)
            library.m_error = QString::fromUtf8(sqlite3_errmsg(library.m_db));
    }
    ~Statement() { sqlite3_finalize(handle); }

    Statement &bind(const QString &value) {
        const QByteArray bytes = value.toUtf8();
        sqlite3_bind_text(handle, ++bound, bytes.constData(), int(bytes.size()), SQLITE_TRANSIENT);
        return *this;
    }
    Statement &bind(qint64 value) {
        sqlite3_bind_int64(handle, ++bound, value);
        return *this;
    }
    Statement &bind(int value) { return bind(qint64(value)); }
    Statement &bindOrNull(const QString &value) {
        if (value.isEmpty()) {
            sqlite3_bind_null(handle, ++bound);
            return *this;
        }
        return bind(value);
    }

    bool next() { return handle && sqlite3_step(handle) == SQLITE_ROW; }
    bool run() {
        if (handle && sqlite3_step(handle) == SQLITE_DONE)
            return true;
        library.m_error = QString::fromUtf8(sqlite3_errmsg(library.m_db));
        return false;
    }

    QString text(int column) const {
        return QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(handle, column)), sqlite3_column_bytes(handle, column));
    }
    qint64 number(int column) const { return sqlite3_column_int64(handle, column); }

    Library &library;
    sqlite3_stmt *handle = nullptr;
    int bound = 0;
};

Library::Library(const QString &path) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    if (sqlite3_open_v2(path.toUtf8().constData(), &m_db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_NOMUTEX, nullptr) !=
        SQLITE_OK) {
        m_error = m_db ? QString::fromUtf8(sqlite3_errmsg(m_db)) : QStringLiteral("out of memory");
        sqlite3_close(m_db);
        m_db = nullptr;
        return;
    }
    sqlite3_busy_timeout(m_db, 5000);
    QLockFile turn(path + ".lock");
    if (Statement mode(*this, "PRAGMA journal_mode"); !mode.next() || mode.text(0) != "wal")
        turn.lock();
    if (!execute("PRAGMA journal_mode=WAL") || !execute("PRAGMA foreign_keys=ON") || !execute("PRAGMA synchronous=NORMAL") || !migrate()) {
        sqlite3_close(m_db);
        m_db = nullptr;
    }
}

Library::~Library() { sqlite3_close(m_db); }

bool Library::execute(const char *sql) {
    char *message = nullptr;
    if (sqlite3_exec(m_db, sql, nullptr, nullptr, &message) == SQLITE_OK)
        return true;
    m_error = QString::fromUtf8(message);
    sqlite3_free(message);
    return false;
}

bool Library::migrate() {
    constexpr int newest = int(std::size(steps));
    return transaction([this] {
        int version = 0;
        {
            Statement read(*this, "PRAGMA user_version");
            if (read.next())
                version = int(read.number(0));
        }
        if (version > newest) {
            m_error = QStringLiteral("the library was written by a newer PaperShelf");
            return false;
        }
        for (; version < newest; ++version)
            if (!execute(steps[version]))
                return false;
        return execute(files) && execute(QByteArray("PRAGMA user_version=" + QByteArray::number(newest)).constData());
    });
}

bool Library::transaction(const std::function<bool()> &work) {
    if (m_depth > 0)
        return work();
    if (!execute("BEGIN IMMEDIATE"))
        return false;
    ++m_depth;
    const bool good = work();
    --m_depth;
    if (good && execute("COMMIT"))
        return true;
    const QString reason = m_error;
    execute("ROLLBACK");
    m_error = reason;
    return false;
}

QList<Paper> Library::papers() {
    QList<Paper> out;
    const QHash<QString, QStringList> tags = tagsByPath();
    Statement rows(*this, R"sql(
SELECT f.path, f.root, f.byte_count, f.modified_ns, f.inode, f.page_count,
       coalesce(json_extract(d.document_info, '$.year'), f.year), f.locked, f.unreadable,
       d.id, d.title, d.author, l.first_seen_at, r.page, r.updated_at, t.document_id IS NOT NULL,
       json_extract(d.document_info, '$.edited') IS NOT NULL
FROM file_facts f JOIN locations l ON l.path = f.path JOIN documents d ON d.id = l.document_id
LEFT JOIN reading_positions r ON r.document_id = d.id
LEFT JOIN extracted_text t ON t.document_id = d.id)sql");
    while (rows.next()) {
        Paper paper;
        paper.path = rows.text(0);
        paper.root = rows.text(1);
        paper.bytes = rows.number(2);
        paper.modified = rows.number(3);
        paper.inode = quint64(rows.number(4));
        paper.pages = int(rows.number(5));
        paper.year = int(rows.number(6));
        paper.locked = rows.number(7);
        paper.unreadable = rows.number(8);
        paper.documentId = rows.text(9);
        paper.title = rows.text(10);
        paper.author = rows.text(11);
        paper.added = seconds(rows.text(12));
        paper.page = int(rows.number(13));
        paper.opened = seconds(rows.text(14));
        paper.indexed = rows.number(15);
        paper.edited = rows.number(16);
        paper.tags = tags.value(paper.path);
        out.append(paper);
    }
    return out;
}

QString Library::documentAt(const QString &path) {
    Statement find(*this, "SELECT document_id FROM locations WHERE path = ?");
    find.bind(path);
    return find.next() ? find.text(0) : QString();
}

QString Library::ensureDocument(const Paper &paper) {
    const QString stamp = now();
    QString id;
    const bool good = transaction([&] {
        id = documentAt(paper.path);
        if (id.isEmpty()) {
            id = QUuid::createUuid().toString(QUuid::WithoutBraces).toUpper();
            if (!Statement(*this, "INSERT INTO documents(id, first_seen_at, last_seen_at) VALUES(?, ?, ?)")
                     .bind(id)
                     .bind(stamp)
                     .bind(stamp)
                     .run() ||
                !Statement(*this, "INSERT INTO locations(path, document_id, first_seen_at, last_seen_at) VALUES(?, ?, ?, ?)")
                     .bind(paper.path)
                     .bind(id)
                     .bind(stamp)
                     .bind(stamp)
                     .run())
                return false;
        }
        return Statement(*this, R"sql(UPDATE documents SET last_seen_at = ?, byte_count = ?, page_count = ?,
title = CASE WHEN json_extract(document_info, '$.edited') THEN title ELSE coalesce(?, title) END,
author = CASE WHEN json_extract(document_info, '$.edited') THEN author ELSE coalesce(?, author) END WHERE id = ?)sql")
                   .bind(stamp)
                   .bind(paper.bytes)
                   .bind(paper.pages)
                   .bindOrNull(paper.title)
                   .bindOrNull(paper.author)
                   .bind(id)
                   .run() &&
               Statement(*this, "UPDATE locations SET last_seen_at = ? WHERE path = ?").bind(stamp).bind(paper.path).run();
    });
    return good ? id : QString();
}

void Library::readDetails(Paper &paper) {
    Statement find(*this, R"sql(SELECT d.title, d.author, coalesce(json_extract(d.document_info, '$.year'), f.year),
json_extract(d.document_info, '$.edited') IS NOT NULL FROM locations l JOIN documents d ON d.id = l.document_id JOIN file_facts f ON f.path = l.path WHERE l.path = ?)sql");
    find.bind(paper.path);
    if (!find.next())
        return;
    paper.title = find.text(0);
    paper.author = find.text(1);
    paper.year = int(find.number(2));
    paper.edited = find.number(3);
}

bool Library::saveDetails(const QString &path, const QString &title, const QString &author, int year) {
    return Statement(*this, R"sql(UPDATE documents SET title = ?, author = ?,
document_info = json_set(document_info, '$.edited', json('true'), '$.year', nullif(?, 0))
WHERE id = (SELECT document_id FROM locations WHERE path = ?))sql")
        .bindOrNull(title)
        .bindOrNull(author)
        .bind(year)
        .bind(path)
        .run();
}

bool Library::saveFacts(const Paper &paper) {
    return Statement(*this, R"sql(
INSERT INTO file_facts(path, root, byte_count, modified_ns, inode, page_count, year, locked, unreadable)
VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?) ON CONFLICT(path) DO UPDATE SET root = excluded.root,
byte_count = excluded.byte_count, modified_ns = excluded.modified_ns, inode = excluded.inode,
page_count = excluded.page_count, year = excluded.year, locked = excluded.locked, unreadable = excluded.unreadable)sql")
        .bind(paper.path)
        .bind(paper.root)
        .bind(paper.bytes)
        .bind(paper.modified)
        .bind(qint64(paper.inode))
        .bind(paper.pages)
        .bind(paper.year)
        .bind(int(paper.locked))
        .bind(int(paper.unreadable))
        .run();
}

bool Library::forgetFile(const QString &path) { return Statement(*this, "DELETE FROM file_facts WHERE path = ?").bind(path).run(); }

bool Library::moveFile(const QString &from, const QString &to) {
    return transaction([&] {
        if (documentAt(from).isEmpty())
            return !documentAt(to).isEmpty();
        return Statement(*this, "DELETE FROM locations WHERE path = ?").bind(to).run() &&
               Statement(*this, "UPDATE locations SET path = ?, last_seen_at = ? WHERE path = ?").bind(to).bind(now()).bind(from).run() &&
               Statement(*this, "DELETE FROM file_facts WHERE path = ?").bind(to).run() &&
               Statement(*this, "UPDATE file_facts SET path = ? WHERE path = ?").bind(to).bind(from).run();
    });
}

QStringList Library::moveFiles(const QList<Move> &moves, QList<Move> *done, bool keepLog) {
    QStringList problems;
    qint64 batch = 0;
    constexpr qsizetype together = 64;
    for (qsizetype at = 0; at < moves.size(); at += together) {
        QList<Move> moved;
        const bool saved = transaction([&] {
            if (batch == 0) {
                Statement last(*this, "SELECT coalesce(max(batch), 0) + 1 FROM file_moves");
                batch = last.next() ? last.number(0) : 1;
            }
            for (const Move &move : moves.mid(at, together)) {
                if (const QString error = Files::move(move.from, move.to); !error.isEmpty()) {
                    problems.append(QFileInfo(move.from).fileName() + ": " + error);
                    continue;
                }
                moved.append(move);
                if (!documentAt(move.from).isEmpty() && !moveFile(move.from, move.to))
                    return false;
                if (keepLog && !Statement(*this, "INSERT INTO file_moves(batch, source, target) VALUES(?, ?, ?)")
                                    .bind(batch)
                                    .bind(move.from)
                                    .bind(move.to)
                                    .run())
                    return false;
            }
            return true;
        });
        if (!saved) {
            problems.append(m_error);
            for (auto move = moved.crbegin(); move != moved.crend(); ++move)
                Files::move(move->to, move->from);
            break;
        }
        done->append(moved);
    }
    return problems;
}

QList<Move> Library::lastMoves() {
    QList<Move> out;
    Statement rows(*this, "SELECT target, source FROM file_moves WHERE batch = (SELECT max(batch) FROM file_moves) ORDER BY id DESC");
    while (rows.next())
        out.append({rows.text(0), rows.text(1)});
    return out;
}

bool Library::forgetLastMoves() { return execute("DELETE FROM file_moves WHERE batch = (SELECT max(batch) FROM file_moves)"); }

QStringList Library::dismissedDuplicates() {
    QStringList out;
    Statement rows(*this, "SELECT group_id FROM dismissed_duplicates");
    while (rows.next())
        out.append(rows.text(0));
    return out;
}

bool Library::dismissDuplicates(const QString &group) {
    return Statement(*this, "INSERT OR IGNORE INTO dismissed_duplicates(group_id, dismissed_at) VALUES(?, ?)")
        .bind(group)
        .bind(now())
        .run();
}

bool Library::forgetDismissed() { return execute("DELETE FROM dismissed_duplicates"); }

bool Library::inherit(const QString &keeper, const QString &spare) {
    const QString to = documentAt(keeper);
    const QString from = documentAt(spare);
    if (to.isEmpty() || from.isEmpty() || to == from)
        return true;
    return transaction([&] {
        for (
            const char *copy :
            {"INSERT OR IGNORE INTO document_tags(document_id, tag_id) SELECT ?, tag_id FROM document_tags WHERE document_id = ?",
             "INSERT OR IGNORE INTO bibtex_entries(document_id, entry, origin, updated_at) SELECT ?, entry, origin, updated_at FROM bibtex_entries WHERE document_id = ?",
             "INSERT OR IGNORE INTO bookmarks(document_id, page, label, created_at, updated_at) SELECT ?, page, label, created_at, updated_at FROM bookmarks WHERE document_id = ?",
             "INSERT OR IGNORE INTO reading_positions(document_id, page, page_count, updated_at) SELECT ?, page, page_count, updated_at FROM reading_positions WHERE document_id = ?"})
            if (!Statement(*this, copy).bind(to).bind(from).run())
                return false;
        return true;
    });
}

bool Library::saveText(const QString &documentId, const QString &markdown) {
    const bool clipped = markdown.size() > longestText;
    return Statement(*this, R"sql(
INSERT INTO extracted_text(document_id, markdown, extracted_at, format) VALUES(?, ?, ?, ?)
ON CONFLICT(document_id) DO UPDATE SET markdown = excluded.markdown, extracted_at = excluded.extracted_at,
format = excluded.format)sql")
        .bind(documentId)
        .bind(clipped ? markdown.left(longestText) : markdown)
        .bind(now())
        .bind(clipped ? QStringLiteral("markdown-v1-clipped") : QStringLiteral("markdown-v1"))
        .run();
}

QString Library::textOf(const QString &path, qsizetype limit) {
    Statement find(*this, R"sql(SELECT substr(t.markdown, 1, ?) FROM extracted_text t JOIN locations l ON l.document_id = t.document_id
WHERE l.path = ?)sql");
    find.bind(qint64(limit)).bind(path);
    return find.next() ? find.text(0) : QString();
}

bool Library::markTextStale(const QString &documentId) {
    return Statement(*this, "UPDATE extracted_text SET format = NULL WHERE document_id = ? AND format IS NOT NULL").bind(documentId).run();
}

QStringList Library::pathsWithoutText(int limit) {
    QStringList out;
    Statement rows(*this, R"sql(SELECT f.path FROM file_facts f JOIN locations l ON l.path = f.path
LEFT JOIN extracted_text t ON t.document_id = l.document_id
WHERE (t.document_id IS NULL OR t.format IS NULL) AND f.locked = 0 AND f.unreadable = 0 LIMIT ?)sql");
    rows.bind(limit);
    while (rows.next())
        out.append(rows.text(0));
    return out;
}

int Library::textCount() {
    Statement count(*this, R"sql(SELECT count(*) FROM file_facts f JOIN locations l ON l.path = f.path
JOIN extracted_text t ON t.document_id = l.document_id)sql");
    return count.next() ? int(count.number(0)) : 0;
}

QString Library::matchQuery(const QString &query) {
    QStringList pieces;
    static const QRegularExpression piece("\"([^\"]+)\"|(\\S+)");
    auto found = piece.globalMatch(query);
    while (found.hasNext()) {
        const auto match = found.next();
        const bool phrase = !match.captured(1).isEmpty();
        QString words = phrase ? match.captured(1) : match.captured(2);
        words.remove('"');
        static const QRegularExpression letters("[\\p{L}\\p{N}]");
        if (words.contains(letters))
            pieces.append('"' + words + '"' + (phrase ? "" : "*"));
    }
    return pieces.join(' ');
}

QString TextHit::words() const {
    QString best;
    static const QRegularExpression run("\\x02([^\\x03]*)\\x03");
    const QString joined = QString(snippet).replace(QStringLiteral("\x03 \x02"), " ");
    auto found = run.globalMatch(joined);
    while (found.hasNext()) {
        const QString words = found.next().captured(1);
        if (words.size() > best.size())
            best = words;
    }
    return best;
}

QList<TextHit> Library::searchText(const QString &query, int limit) {
    QList<TextHit> out;
    const QString match = matchQuery(query);
    if (match.isEmpty())
        return out;
    Statement rows(*this, R"sql(
SELECT t.document_id, t.markdown, snippet(extracted_text_fts, 0, char(2), char(3), '…', 18)
FROM extracted_text_fts JOIN extracted_text t ON t.rowid = extracted_text_fts.rowid
WHERE extracted_text_fts MATCH ? ORDER BY extracted_text_fts.rank LIMIT ?)sql");
    rows.bind(match).bind(limit);
    while (rows.next()) {
        Statement place(*this, R"sql(SELECT f.path, d.title FROM documents d JOIN locations l ON l.document_id = d.id
JOIN file_facts f ON f.path = l.path WHERE d.id = ? LIMIT 1)sql");
        place.bind(rows.text(0));
        if (!place.next())
            continue;
        TextHit hit;
        hit.path = place.text(0);
        hit.title = place.text(1);
        const QString text = rows.text(1);
        QString snippet = rows.text(2);
        QString plain = snippet;
        plain.remove(QChar(2)).remove(QChar(3)).remove(QChar(0x2026));
        const qsizetype at = text.indexOf(plain.trimmed());
        static const QRegularExpression heading("^## Page (\\d+)$", QRegularExpression::MultilineOption);
        const qsizetype word = at < 0 ? -1 : at + std::max<qsizetype>(0, snippet.indexOf(QChar(2)));
        auto pages = heading.globalMatch(text.left(std::max<qsizetype>(0, word)));
        while (pages.hasNext())
            hit.page = pages.next().captured(1).toInt();
        static const QRegularExpression marker("## Page \\d+");
        hit.snippet = snippet.remove(marker).simplified();
        out.append(hit);
    }
    return out;
}

QStringList Library::pathsMatchingText(const QString &query) {
    QStringList out;
    const QString match = matchQuery(query);
    if (match.isEmpty())
        return out;
    Statement rows(*this, R"sql(SELECT l.path FROM extracted_text_fts x JOIN extracted_text t ON t.rowid = x.rowid
JOIN locations l ON l.document_id = t.document_id WHERE extracted_text_fts MATCH ?)sql");
    rows.bind(match);
    while (rows.next())
        out.append(rows.text(0));
    return out;
}

int Library::readingPage(const QString &path) {
    Statement find(*this, "SELECT r.page FROM reading_positions r JOIN locations l ON l.document_id = r.document_id WHERE l.path = ?");
    find.bind(path);
    return find.next() ? int(find.number(0)) : 0;
}

bool Library::saveReadingPage(const QString &path, int page, int pageCount) {
    Paper paper;
    paper.path = path;
    return transaction([&] {
        QString id = documentAt(path);
        if (id.isEmpty())
            id = ensureDocument(paper);
        return !id.isEmpty() &&
               Statement(*this, R"sql(INSERT INTO reading_positions(document_id, page, page_count, updated_at) VALUES(?, ?, ?, ?)
ON CONFLICT(document_id) DO UPDATE SET page = excluded.page, page_count = excluded.page_count, updated_at = excluded.updated_at)sql")
                   .bind(id)
                   .bind(page)
                   .bind(pageCount)
                   .bind(now())
                   .run();
    });
}

QList<Bookmark> Library::bookmarks(const QString &path) {
    QList<Bookmark> out;
    Statement rows(*this, R"sql(SELECT b.id, b.page, b.label FROM bookmarks b JOIN locations l ON l.document_id = b.document_id
WHERE l.path = ? ORDER BY b.page, b.created_at)sql");
    rows.bind(path);
    while (rows.next())
        out.append({rows.number(0), int(rows.number(1)), rows.text(2)});
    return out;
}

bool Library::addBookmark(const QString &path, int page, const QString &label) {
    Paper paper;
    paper.path = path;
    const QString stamp = now();
    return transaction([&] {
        QString id = documentAt(path);
        if (id.isEmpty())
            id = ensureDocument(paper);
        return !id.isEmpty() &&
               Statement(*this, "INSERT OR IGNORE INTO bookmarks(document_id, page, label, created_at, updated_at) VALUES(?, ?, ?, ?, ?)")
                   .bind(id)
                   .bind(page)
                   .bind(label)
                   .bind(stamp)
                   .bind(stamp)
                   .run();
    });
}

bool Library::renameBookmark(qint64 id, const QString &label) {
    return Statement(*this, "UPDATE bookmarks SET label = ?, updated_at = ? WHERE id = ?").bind(label).bind(now()).bind(id).run();
}

bool Library::removeBookmark(qint64 id) { return Statement(*this, "DELETE FROM bookmarks WHERE id = ?").bind(id).run(); }

QString Library::cleanTag(const QString &name) { return QString(name).remove('"').simplified(); }

qint64 Library::tagId(const QString &name) {
    Statement find(*this, "SELECT id FROM tags WHERE name = ?");
    find.bind(cleanTag(name));
    return find.next() ? find.number(0) : 0;
}

QStringList Library::tagNames() {
    QStringList out;
    Statement rows(*this, "SELECT name FROM tags ORDER BY name");
    while (rows.next())
        out.append(rows.text(0));
    return out;
}

QHash<QString, QStringList> Library::tagsByPath() {
    QHash<QString, QStringList> out;
    Statement rows(*this, R"sql(SELECT l.path, t.name FROM document_tags d JOIN tags t ON t.id = d.tag_id
JOIN locations l ON l.document_id = d.document_id ORDER BY t.name)sql");
    while (rows.next())
        out[rows.text(0)].append(rows.text(1));
    return out;
}

bool Library::changeTags(const QString &path, const QStringList &add, const QStringList &remove) {
    Paper paper;
    paper.path = path;
    return transaction([&] {
        QString id = documentAt(path);
        if (id.isEmpty())
            id = ensureDocument(paper);
        if (id.isEmpty())
            return false;
        for (const QString &wanted : add) {
            const QString name = cleanTag(wanted);
            if (!name.isEmpty() && (!Statement(*this, "INSERT OR IGNORE INTO tags(name) VALUES(?)").bind(name).run() ||
                                    !Statement(*this, "INSERT OR IGNORE INTO document_tags(document_id, tag_id) VALUES(?, ?)")
                                         .bind(id)
                                         .bind(tagId(name))
                                         .run()))
                return false;
        }
        for (const QString &name : remove)
            if (!Statement(*this, "DELETE FROM document_tags WHERE document_id = ? AND tag_id = ?").bind(id).bind(tagId(name)).run())
                return false;
        return true;
    });
}

bool Library::renameTag(const QString &from, const QString &to) {
    return transaction([&] {
        const QString name = cleanTag(to);
        const qint64 old = tagId(from);
        const qint64 taken = tagId(name);
        if (!old || name.isEmpty())
            return false;
        if (!taken || taken == old)
            return Statement(*this, "UPDATE tags SET name = ? WHERE id = ?").bind(name).bind(old).run();
        return Statement(
                   *this,
                   "INSERT OR IGNORE INTO document_tags(document_id, tag_id) SELECT document_id, ? FROM document_tags WHERE tag_id = ?")
                   .bind(taken)
                   .bind(old)
                   .run() &&
               Statement(*this, "DELETE FROM tags WHERE id = ?").bind(old).run();
    });
}

bool Library::deleteTag(const QString &name) { return Statement(*this, "DELETE FROM tags WHERE id = ?").bind(tagId(name)).run(); }

KeptEntry Library::bibtex(const QString &path) {
    Statement find(*this,
                   R"sql(SELECT b.entry, b.origin, b.updated_at FROM bibtex_entries b JOIN locations l ON l.document_id = b.document_id
WHERE l.path = ?)sql");
    find.bind(path);
    return find.next() ? KeptEntry{find.text(0), find.text(1), QDateTime::fromString(find.text(2), Qt::ISODateWithMs)} : KeptEntry();
}

QHash<QString, KeptEntry> Library::allBibtex() {
    QHash<QString, KeptEntry> out;
    Statement rows(
        *this, "SELECT l.path, b.entry, b.origin, b.updated_at FROM bibtex_entries b JOIN locations l ON l.document_id = b.document_id");
    while (rows.next())
        out.insert(rows.text(0), {rows.text(1), rows.text(2), QDateTime::fromString(rows.text(3), Qt::ISODateWithMs)});
    return out;
}

bool Library::saveBibtex(const QString &path, const QString &entry, const QString &origin) {
    Paper paper;
    paper.path = path;
    return transaction([&] {
        QString id = documentAt(path);
        if (id.isEmpty())
            id = ensureDocument(paper);
        return !id.isEmpty() && Statement(*this, R"sql(INSERT INTO bibtex_entries(document_id, entry, origin, updated_at) VALUES(?, ?, ?, ?)
ON CONFLICT(document_id) DO UPDATE SET entry = excluded.entry, origin = excluded.origin, updated_at = excluded.updated_at)sql")
                                    .bind(id)
                                    .bind(entry)
                                    .bind(origin)
                                    .bind(now())
                                    .run();
    });
}

bool Library::forgetBibtex(const QString &path) {
    return Statement(*this, "DELETE FROM bibtex_entries WHERE document_id = (SELECT document_id FROM locations WHERE path = ?)")
        .bind(path)
        .run();
}
