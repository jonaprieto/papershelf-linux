#include "scanner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <dirent.h>
#include <fcntl.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

#include "pdf.h"

namespace {

constexpr qsizetype readBatch = 64;

QString globToPattern(const QString &glob) {
    QString out;
    for (qsizetype i = 0; i < glob.size(); ++i) {
        const QChar c = glob[i];
        if (c == '*' && glob.mid(i, 3) == "**/") {
            out += "(?:.*/)?";
            i += 2;
        } else if (c == '*' && glob.mid(i, 2) == "**") {
            out += ".*";
            ++i;
        } else if (c == '*') {
            out += "[^/]*";
        } else if (c == '?') {
            out += "[^/]";
        } else if (c == '[') {
            const qsizetype end = glob.indexOf(']', i + 2);
            if (end < 0) {
                out += "\\[";
            } else {
                QString set = glob.mid(i + 1, end - i - 1).replace('\\', "\\\\");
                if (set.startsWith('!'))
                    set[0] = '^';
                out += '[' + set + ']';
                i = end;
            }
        } else if (c == '\\' && i + 1 < glob.size()) {
            out += QRegularExpression::escape(QString(glob[++i]));
        } else {
            out += QRegularExpression::escape(QString(c));
        }
    }
    return QRegularExpression::anchoredPattern(out);
}

bool usefulTitle(const QString &title) {
    static const QRegularExpression noise("^(untitled.*|microsoft (word|powerpoint).*|title|.*\\.(dvi|tex|docx?|pptx?|pdf|indd|qxd|ps))$",
                                          QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression letter("\\p{L}{2}");
    return title.contains(letter) && !noise.match(title).hasMatch();
}

int yearIn(const QString &name) {
    static const QRegularExpression year("(?<!\\d)((?:19|20)\\d{2})(?!\\d)");
    const auto match = year.match(name);
    return match.hasMatch() ? match.captured(1).toInt() : 0;
}

} // namespace

void IgnoreRules::read(const QString &folder) {
    QFile file(folder + "/.gitignore");
    if (!file.open(QIODevice::ReadOnly))
        return;
    while (!file.atEnd()) {
        QString line = QString::fromUtf8(file.readLine());
        while (line.endsWith('\n') || line.endsWith('\r'))
            line.chop(1);
        while (line.endsWith(' ') && !line.endsWith("\\ "))
            line.chop(1);
        if (line.isEmpty() || line.startsWith('#'))
            continue;
        Rule rule{folder + '/', {}, false, false, false};
        if (line.startsWith('!')) {
            rule.negated = true;
            line.remove(0, 1);
        }
        if (line.endsWith('/')) {
            rule.folderOnly = true;
            line.chop(1);
        }
        rule.anchored = line.contains('/');
        if (line.startsWith('/'))
            line.remove(0, 1);
        rule.pattern.setPattern(globToPattern(line));
        if (!line.isEmpty() && rule.pattern.isValid())
            m_rules.append(rule);
    }
}

bool IgnoreRules::ignores(const QString &path, bool folder) const {
    for (auto rule = m_rules.crbegin(); rule != m_rules.crend(); ++rule) {
        if ((rule->folderOnly && !folder) || !path.startsWith(rule->base))
            continue;
        const QString subject = rule->anchored ? path.mid(rule->base.size()) : path.section('/', -1);
        if (rule->pattern.match(subject).hasMatch())
            return !rule->negated;
    }
    return false;
}

namespace {

class Walker {
public:
    Walker(bool followIgnore, const std::atomic<bool> &stop) : m_followIgnore(followIgnore), m_stop(stop) {}

    Walk walk(const QStringList &roots) {
        for (const QString &root : roots) {
            struct stat info;
            if (stat(QFile::encodeName(root).constData(), &info) != 0)
                m_walk.missingRoots.append(root);
            else if (S_ISREG(info.st_mode))
                addFile(QFileInfo(root).canonicalFilePath(), root, info);
            else
                walkRoot(root);
        }
        return m_walk;
    }

private:
    struct Pending {
        QString folder;
        IgnoreRules rules;
    };
    using Handle = std::unique_ptr<DIR, decltype([](DIR *handle) { closedir(handle); })>;

    void addFile(const QString &path, const QString &root, const struct stat &info) {
        if (!S_ISREG(info.st_mode) || m_seenFiles.contains(path))
            return;
        m_seenFiles.insert(path);
        m_walk.files.append({path, root, info.st_size, Files::modified(info), info.st_ino});
    }

    static IgnoreRules rulesAbove(const QString &root) {
        QStringList above;
        for (QString folder = QDir(root).absolutePath();;) {
            above.prepend(folder);
            if (QFileInfo::exists(folder + "/.git") || folder == "/")
                break;
            folder = QFileInfo(folder).absolutePath();
        }
        IgnoreRules rules;
        if (QFileInfo::exists(above.constFirst() + "/.git"))
            for (qsizetype i = 0; i + 1 < above.size(); ++i)
                rules.read(above[i]);
        return rules;
    }

    void walkRoot(const QString &root) {
        m_pending = {{root, m_followIgnore ? rulesAbove(root) : IgnoreRules()}};
        while (!m_pending.isEmpty() && !m_stop)
            walkFolder(m_pending.takeLast(), root);
    }

    bool isNew(int folder) {
        struct stat info;
        if (fstat(folder, &info) != 0)
            return false;
        const quint64 identity = info.st_ino ^ (quint64(info.st_dev) << 40);
        if (m_seenFolders.contains(identity))
            return false;
        m_seenFolders.insert(identity);
        return true;
    }

    void walkFolder(Pending here, const QString &root) {
        const Handle handle(opendir(QFile::encodeName(here.folder).constData()));
        if (!handle || !isNew(dirfd(handle.get())))
            return;
        m_walk.folders.append(here.folder);
        if (m_followIgnore)
            here.rules.read(here.folder);
        while (const dirent *entry = readdir(handle.get()))
            if (entry->d_name[0] != '.')
                look(here, *entry, dirfd(handle.get()), root);
    }

    void look(const Pending &here, const dirent &entry, int folder, const QString &root) {
        const QString name = QFile::decodeName(entry.d_name);
        const bool pdf = name.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive);
        struct stat info;
        if ((entry.d_type == DT_REG && !pdf) || fstatat(folder, entry.d_name, &info, 0) != 0)
            return;
        const bool linked = entry.d_type == DT_LNK;
        const bool inner = S_ISDIR(info.st_mode);
        const QString path = here.folder + '/' + name;
        if ((inner ? linked : !pdf) || (m_followIgnore && here.rules.ignores(path, inner)))
            return;
        if (inner)
            m_pending.append({path, here.rules});
        else
            addFile(linked ? QFileInfo(path).canonicalFilePath() : path, root, info);
    }

    const bool m_followIgnore;
    const std::atomic<bool> &m_stop;
    Walk m_walk;
    QList<Pending> m_pending;
    QSet<quint64> m_seenFolders;
    QSet<QString> m_seenFiles;
};

} // namespace

Walk walkSources(const QStringList &roots, bool followIgnore, const std::atomic<bool> &stop) {
    return Walker(followIgnore, stop).walk(roots);
}

FolderWatcher::FolderWatcher(QObject *parent) : QObject(parent) {
    m_settle.setSingleShot(true);
    m_settle.setInterval(400);
    connect(&m_settle, &QTimer::timeout, this, &FolderWatcher::changed);
    m_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (m_fd < 0)
        return;
    m_notifier = std::make_unique<QSocketNotifier>(m_fd, QSocketNotifier::Read);
    connect(m_notifier.get(), &QSocketNotifier::activated, this, &FolderWatcher::drain);
}

FolderWatcher::~FolderWatcher() {
    m_notifier.reset();
    if (m_fd >= 0)
        close(m_fd);
}

void FolderWatcher::setFolders(const QStringList &folders) {
    if (m_fd < 0)
        return;
    const QSet<QString> wanted(folders.begin(), folders.end());
    for (auto it = m_watches.begin(); it != m_watches.end();) {
        if (wanted.contains(it.key())) {
            ++it;
        } else {
            inotify_rm_watch(m_fd, it.value());
            it = m_watches.erase(it);
        }
    }
    constexpr uint32_t events =
        IN_CLOSE_WRITE | IN_MOVED_FROM | IN_MOVED_TO | IN_CREATE | IN_DELETE | IN_DELETE_SELF | IN_MOVE_SELF | IN_ONLYDIR;
    for (const QString &folder : folders) {
        if (m_watches.contains(folder))
            continue;
        const int watch = inotify_add_watch(m_fd, QFile::encodeName(folder).constData(), events);
        if (watch >= 0) {
            m_watches.insert(folder, watch);
        } else if (errno == ENOSPC) {
            emit limitReached();
            return;
        }
    }
}

void FolderWatcher::drain() {
    alignas(inotify_event) char buffer[64 * 1024];
    bool relevant = false;
    for (ssize_t size; (size = read(m_fd, buffer, sizeof buffer)) > 0;) {
        for (ssize_t at = 0; at < size;) {
            const auto *event = reinterpret_cast<const inotify_event *>(buffer + at);
            at += ssize_t(sizeof(inotify_event) + event->len);
            if (event->mask & (IN_Q_OVERFLOW | IN_DELETE_SELF | IN_MOVE_SELF)) {
                relevant = true;
                continue;
            }
            if (event->len == 0 || event->name[0] == '.')
                continue;
            const QByteArray name(event->name);
            if (event->mask & IN_ISDIR)
                relevant = true;
            else if (name.toLower().endsWith(".pdf") && !(event->mask & IN_CREATE))
                relevant = true;
        }
    }
    if (relevant)
        m_settle.start();
}

Indexer::Indexer(const QString &libraryPath) : m_libraryPath(libraryPath) {
    m_pool.setMaxThreadCount(std::clamp(QThread::idealThreadCount() / 2, 1, 8));
    m_pool.setThreadPriority(QThread::LowPriority);
}

void Indexer::start() {
    m_library = std::make_unique<Library>(m_libraryPath);
    if (!m_library->isOpen()) {
        emit failed(m_library->error());
        return;
    }
    m_watcher = std::make_unique<FolderWatcher>();
    connect(m_watcher.get(), &FolderWatcher::changed, this, &Indexer::rescan);
    connect(m_watcher.get(), &FolderWatcher::limitReached, this, &Indexer::watchLimitReached);
    m_textTimer = std::make_unique<QTimer>();
    m_textTimer->setSingleShot(true);
    connect(m_textTimer.get(), &QTimer::timeout, this, &Indexer::indexNext);
    const QList<Paper> papers = m_library->papers();
    for (const Paper &paper : papers)
        m_known.insert(paper.path, paper);
    emit loaded(papers);
}

void Indexer::setSources(const QStringList &roots, bool followIgnore, bool watch, bool indexText) {
    m_roots = roots;
    m_followIgnore = followIgnore;
    m_watch = watch;
    m_indexText = indexText;
    rescan();
}

void Indexer::setPasswords(const QStringList &passwords) {
    if (m_passwords == passwords)
        return;
    m_passwords = passwords;
    for (Paper &paper : m_known)
        if (paper.locked)
            paper.modified = 0;
}

void Indexer::rescan() {
    if (m_library && m_library->isOpen() && !m_stop)
        scan();
}

Paper Indexer::readPaper(const FoundFile &file, const QStringList &passwords) {
    Paper paper;
    paper.path = file.path;
    paper.root = file.root;
    paper.bytes = file.bytes;
    paper.modified = file.modified;
    paper.inode = file.inode;
    PdfFile pdf;
    if (pdf.open(file.path, passwords)) {
        const DocumentInfo info = pdf.info();
        if (usefulTitle(info.title))
            paper.title = info.title;
        paper.author = info.author;
        paper.pages = pdf.pageCount();
        paper.year = info.year;
    } else {
        paper.locked = pdf.isLocked();
        paper.unreadable = !paper.locked;
    }
    if (const int year = yearIn(paper.fileName()))
        paper.year = year;
    return paper;
}

QString Indexer::readText(const QString &path, const QStringList &passwords) {
    PdfFile pdf;
    QString out;
    if (!pdf.open(path, passwords))
        return out;
    for (int page = 0; page < pdf.pageCount() && out.size() < 2'000'000; ++page) {
        const QString text = pdf.text(page).text.trimmed();
        if (!text.isEmpty())
            out += QStringLiteral("## Page %1\n\n%2\n\n").arg(page + 1).arg(text);
    }
    return out;
}

void Indexer::scan() {
    emit progress("scan", 0, 0);
    const Walk walk = walkSources(m_roots, m_followIgnore, m_stop);
    if (m_stop)
        return;
    if (m_waiting > 0) {
        m_unfinished = true;
        emit progress("", 0, 0);
        return;
    }
    emit sourcesMissing(walk.missingRoots);
    m_watcher->setFolders(m_watch ? walk.folders : QStringList());
    QStringList gone = goneSince(walk);
    const QList<FoundFile> fresh = matchKnown(walk.files, gone);
    forget(gone);
    readAll(fresh);
    emit progress("", 0, 0);
    emit textCounted(m_library->textCount());
    if (m_indexText)
        m_textTimer->start(0);
}

QStringList Indexer::goneSince(const Walk &walk) const {
    QSet<QString> found;
    for (const FoundFile &file : walk.files)
        found.insert(file.path);
    QStringList gone;
    for (const Paper &paper : m_known)
        if (!found.contains(paper.path) && !walk.missingRoots.contains(paper.root))
            gone.append(paper.path);
    return gone;
}

QList<FoundFile> Indexer::matchKnown(const QList<FoundFile> &files, QStringList &gone) {
    QHash<QPair<qint64, qint64>, QString> goneByStamp;
    for (const QString &path : std::as_const(gone))
        if (const Paper paper = m_known.value(path); m_roots.contains(paper.root))
            goneByStamp.insert({paper.bytes, paper.modified}, path);
    QList<FoundFile> fresh;
    QList<Move> moves;
    for (const FoundFile &file : files) {
        const auto known = m_known.find(file.path);
        if (known != m_known.end() && known->modified == file.modified && known->bytes == file.bytes) {
            if (known->root != file.root) {
                known->root = file.root;
                m_library->saveFacts(*known);
            }
            continue;
        }
        const QString before = known == m_known.end() ? goneByStamp.take({file.bytes, file.modified}) : QString();
        if (!before.isEmpty() && m_library->moveFile(before, file.path)) {
            follow({before, file.path}, &file);
            gone.removeOne(before);
            moves.append({before, file.path});
        } else {
            fresh.append(file);
        }
    }
    if (!moves.isEmpty())
        emit moved(moves);
    return fresh;
}

void Indexer::forget(const QStringList &gone) {
    if (gone.isEmpty())
        return;
    m_library->transaction([&] {
        for (const QString &path : gone)
            m_library->forgetFile(path);
        return true;
    });
    for (const QString &path : gone)
        m_known.remove(path);
    emit removed(gone);
}

void Indexer::readAll(const QList<FoundFile> &files) {
    for (qsizetype at = 0; at < files.size() && !m_stop; at += readBatch) {
        if (m_waiting > 0) {
            m_unfinished = true;
            return;
        }
        const QList<FoundFile> batch = files.mid(at, readBatch);
        QList<Paper> papers(batch.size());
        for (qsizetype i = 0; i < batch.size(); ++i)
            m_pool.start([&, i, slot = papers.data() + i] { *slot = readPaper(batch[i], m_passwords); });
        m_pool.waitForDone();
        if (!keep(papers)) {
            emit failed(m_library->error());
            return;
        }
        emit updated(papers);
        emit progress("read", int(at + batch.size()), int(files.size()));
    }
}

bool Indexer::keep(QList<Paper> &papers) {
    const bool saved = m_library->transaction([&] {
        for (Paper &paper : papers) {
            const auto known = m_known.constFind(paper.path);
            paper.documentId = m_library->ensureDocument(paper);
            if (paper.documentId.isEmpty() || !m_library->saveFacts(paper) || !m_library->markTextStale(paper.documentId))
                return false;
            m_library->readDetails(paper);
            paper.page = m_library->readingPage(paper.path);
            paper.added = known == m_known.constEnd() ? QDateTime::currentSecsSinceEpoch() : known->added;
            paper.opened = known == m_known.constEnd() ? 0 : known->opened;
        }
        return true;
    });
    if (!saved)
        return false;
    for (const Paper &paper : std::as_const(papers)) {
        m_known.insert(paper.path, paper);
        m_textFailed.remove(paper.path);
    }
    return true;
}

void Indexer::follow(const Move &move, const FoundFile *file) {
    m_textFailed.remove(move.from);
    if (!m_known.contains(move.from))
        return;
    Paper paper = m_known.take(move.from);
    paper.path = move.to;
    paper.documentId = m_library->documentAt(move.to);
    if (file) {
        paper.root = file->root;
        paper.inode = file->inode;
    }
    if (const int year = yearIn(paper.fileName()); year && !paper.edited)
        paper.year = year;
    m_library->saveFacts(paper);
    m_library->readDetails(paper);
    m_known.insert(move.to, paper);
}

void Indexer::carryOut(const QList<Move> &moves, bool undoing) {
    QList<Move> done;
    const QStringList problems = m_library->moveFiles(moves, &done, !undoing);
    if (undoing)
        m_library->forgetLastMoves();
    m_library->transaction([&] {
        for (const Move &move : std::as_const(done))
            follow(move);
        return true;
    });
    QList<Paper> papers;
    for (const Move &move : std::as_const(done))
        if (m_known.contains(move.to))
            papers.append(m_known[move.to]);
    emit moved(done);
    emit updated(papers);
    emit renamed(int(done.size()), undoing, problems);
}

void Indexer::moveFiles(const QList<Move> &moves) { carryOut(moves, false); }

void Indexer::undoMoves() { carryOut(m_library->lastMoves(), true); }

void Indexer::trashFiles(const QList<Move> &spares) {
    QStringList done;
    QStringList problems;
    for (const auto &[path, keeper] : spares) {
        if (!keeper.isEmpty())
            m_library->inherit(keeper, path);
        if (const QString error = Files::trash(path); !error.isEmpty()) {
            problems.append(QFileInfo(path).fileName() + ": " + error);
            continue;
        }
        m_library->forgetFile(path);
        m_known.remove(path);
        done.append(path);
    }
    emit removed(done);
    emit trashed(int(done.size()), problems);
}

void Indexer::interrupt(const std::function<void()> &work) {
    ++m_waiting;
    QMetaObject::invokeMethod(
        this,
        [this, work] {
            if (m_library && m_library->isOpen())
                work();
            if (--m_waiting == 0 && std::exchange(m_unfinished, false))
                rescan();
        },
        Qt::QueuedConnection);
}

void Indexer::indexNext() {
    if (m_stop || !m_indexText)
        return;
    const int batch = m_pool.maxThreadCount() * 2;
    QStringList paths;
    for (const QString &path : m_library->pathsWithoutText(batch + int(m_textFailed.size())))
        if (!m_textFailed.contains(path) && paths.size() < batch)
            paths.append(path);
    if (paths.isEmpty()) {
        emit progress("", 0, 0);
        return;
    }
    QStringList texts(paths.size());
    for (qsizetype i = 0; i < paths.size(); ++i)
        m_pool.start([&, i, slot = texts.data() + i] { *slot = m_stop ? QString() : readText(paths[i], m_passwords); });
    m_pool.waitForDone();
    if (m_stop)
        return;
    QList<Paper> papers;
    m_library->transaction([&] {
        for (qsizetype i = 0; i < paths.size(); ++i) {
            const QString id = m_library->documentAt(paths[i]);
            if (id.isEmpty() || !m_library->saveText(id, texts[i])) {
                m_textFailed.insert(paths[i]);
                continue;
            }
            Paper &paper = m_known[paths[i]];
            paper.indexed = true;
            m_library->readDetails(paper);
            papers.append(paper);
        }
        return true;
    });
    emit updated(papers);
    const int done = m_library->textCount();
    emit textCounted(done);
    emit progress("text", done, int(m_known.size()));
    m_textTimer->start(0);
}
