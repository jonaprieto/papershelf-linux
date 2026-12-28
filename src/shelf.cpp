#include "shelf.h"

#include <QCollator>
#include <QDateTime>
#include <QRegularExpression>

#include <algorithm>
#include <numeric>

namespace {

double sizeNumber(QString text) {
    double scale = 1;
    text = text.toLower();
    if (text.endsWith('b'))
        text.chop(1);
    if (text.endsWith('k'))
        scale = 1e3;
    else if (text.endsWith('m'))
        scale = 1e6;
    else if (text.endsWith('g'))
        scale = 1e9;
    if (scale > 1)
        text.chop(1);
    return text.toDouble() * scale;
}

QString folded(const QString &text) {
    QString out;
    for (const QChar c : text.normalized(QString::NormalizationForm_D))
        if (c.category() != QChar::Mark_NonSpacing)
            out.append(c.toCaseFolded());
    return out;
}

} // namespace

PaperQuery PaperQuery::parse(const QString &query) {
    PaperQuery out;
    static const QRegularExpression piece("(?:(\\w+):)?([<>])?(?:\"([^\"]*)\"?|([^\\s\"]+))");
    static const QStringList fields{"title", "author", "name", "folder", "year", "pages", "size", "text", "is", "tag"};
    QStringList words;
    QStringList text;
    auto found = piece.globalMatch(query);
    while (found.hasNext()) {
        const auto match = found.next();
        const QString field = match.captured(1).toLower();
        const bool quoted = match.capturedStart(3) >= 0;
        const QString value = quoted ? match.captured(3) : match.captured(4);
        if (value.isEmpty())
            continue;
        if (field == "text") {
            text.append(quoted ? '"' + value + '"' : value);
        } else if (fields.contains(field)) {
            const bool closed = quoted && match.captured(0).endsWith('"');
            out.terms.append({field,
                              field == "tag" && closed      ? QChar('=')
                              : match.captured(2).isEmpty() ? QChar()
                                                            : match.captured(2)[0],
                              folded(value), field == "size" ? sizeNumber(value) : value.toDouble()});
        } else {
            const QString whole = match.captured(1).isEmpty() ? value : match.captured(1) + ':' + value;
            out.terms.append({{}, {}, folded(whole), 0});
            words.append(quoted ? '"' + whole + '"' : whole);
        }
    }
    out.words = words.join(' ');
    out.text = text.join(' ');
    return out;
}

bool PaperQuery::matches(const Paper &paper, const QString &haystack) const {
    auto compare = [](const Term &term, double value) {
        return term.compare == '>' ? value > term.number : term.compare == '<' ? value < term.number : value == term.number;
    };
    for (const Term &term : terms) {
        bool good = true;
        if (term.field.isEmpty())
            good = haystack.contains(term.text);
        else if (term.field == "title")
            good = folded(paper.shownTitle()).contains(term.text);
        else if (term.field == "author")
            good = folded(paper.author).contains(term.text);
        else if (term.field == "name")
            good = folded(paper.fileName()).contains(term.text);
        else if (term.field == "folder")
            good = folded(paper.folder()).contains(term.text);
        else if (term.field == "year")
            good = paper.year > 0 && compare(term, paper.year);
        else if (term.field == "pages")
            good = compare(term, paper.pages);
        else if (term.field == "size")
            good =
                term.compare.isNull() ? qAbs(double(paper.bytes) - term.number) < term.number * 0.05 : compare(term, double(paper.bytes));
        else if (term.field == "tag")
            good = std::any_of(paper.tags.begin(), paper.tags.end(), [&](const QString &tag) {
                return term.compare == '=' ? folded(tag) == term.text : folded(tag).startsWith(term.text);
            });
        else if (term.field == "is")
            good = term.text == "locked"    ? paper.locked
                   : term.text == "broken"  ? paper.unreadable
                   : term.text == "reading" ? paper.page > 1
                                            : false;
        if (!good)
            return false;
    }
    return true;
}

Shelf::Shelf(QObject *parent) : QAbstractListModel(parent) {
    m_settle.setSingleShot(true);
    m_settle.setInterval(200);
    connect(&m_settle, &QTimer::timeout, this, [this] {
        sort();
        filter();
        buildFolders();
        countTags();
        emit papersChanged();
    });
}

int Shelf::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : int(m_visible.size()); }

QHash<int, QByteArray> Shelf::roleNames() const {
    return {{Path, "path"},
            {Title, "title"},
            {Author, "author"},
            {Year, "year"},
            {Pages, "pages"},
            {Size, "size"},
            {Folder, "folder"},
            {FileName, "fileName"},
            {Modified, "modified"},
            {Page, "page"},
            {Opened, "opened"},
            {Locked, "locked"},
            {Unreadable, "unreadable"},
            {Stamp, "stamp"},
            {Snippet, "snippet"},
            {HitPage, "hitPage"},
            {HitWords, "hitWords"},
            {Tags, "tags"}};
}

QVariant Shelf::value(const Paper &paper, int role) const {
    switch (role) {
    case Path:
        return paper.path;
    case Title:
        return paper.shownTitle();
    case Author:
        return paper.author;
    case Year:
        return paper.year;
    case Pages:
        return paper.pages;
    case Size:
        return paper.bytes;
    case Folder:
        return paper.folder();
    case FileName:
        return paper.fileName();
    case Modified:
        return QDateTime::fromMSecsSinceEpoch(paper.modified / 1'000'000);
    case Page:
        return paper.page;
    case Opened:
        return paper.opened;
    case Locked:
        return paper.locked;
    case Unreadable:
        return paper.unreadable;
    case Stamp:
        return QString::number(paper.modified, 36);
    case Snippet:
        return m_hits.value(paper.path).snippet;
    case HitPage:
        return m_hits.value(paper.path).page;
    case HitWords:
        return m_hits.contains(paper.path) ? m_hits.value(paper.path).words() : QString();
    case Tags:
        return paper.tags;
    default:
        return {};
    }
}

QVariant Shelf::data(const QModelIndex &index, int role) const {
    return index.isValid() && index.row() < m_visible.size() ? value(m_papers[m_visible[index.row()]], role) : QVariant();
}

QVariantMap Shelf::details(const QString &path) const {
    const Paper *found = paper(path);
    QVariantMap out;
    if (found)
        for (const auto &[role, name] : roleNames().asKeyValueRange())
            out[QString::fromLatin1(name)] = value(*found, role);
    return out;
}

QVariantMap Shelf::at(int row) const { return row >= 0 && row < m_visible.size() ? details(m_papers[m_visible[row]].path) : QVariantMap(); }

int Shelf::rowOf(const QString &path) const {
    const auto found = m_rows.constFind(m_rows.contains(path) ? path : m_moved.value(path));
    return found == m_rows.constEnd() ? -1 : int(m_visible.indexOf(*found));
}

const Paper *Shelf::paper(const QString &path) const {
    const auto found = m_rows.constFind(path);
    return found == m_rows.constEnd() ? nullptr : &m_papers[*found];
}

QList<Paper> Shelf::shown() const {
    QList<Paper> out;
    out.reserve(m_visible.size());
    for (const int row : m_visible)
        out.append(m_papers[row]);
    return out;
}

QVariantMap Shelf::counts() const {
    const qint64 since = QDateTime::currentSecsSinceEpoch() - qint64(m_recentDays) * 86400;
    int reading = 0;
    int recent = 0;
    int problems = 0;
    for (const Paper &paper : m_papers) {
        reading += paper.page > 1 && paper.page < paper.pages;
        recent += paper.added > since;
        problems += paper.locked || paper.unreadable;
    }
    return {{"all", total()}, {"reading", reading}, {"recent", recent}, {"problems", problems}};
}

QString Shelf::haystack(const Paper &paper) {
    return folded(paper.shownTitle() + '\n' + paper.author + '\n' + paper.path.mid(paper.root.lastIndexOf('/') + 1) + '\n' +
                  (paper.year ? QString::number(paper.year) : QString()));
}

void Shelf::replace(const QList<Paper> &papers) {
    m_papers = papers;
    m_haystacks.clear();
    m_rows.clear();
    for (Paper &paper : m_papers) {
        paper.tags = m_tagsByPath.value(paper.path);
        m_rows.insert(paper.path, int(m_haystacks.size()));
        m_haystacks.append(haystack(paper));
    }
    m_settle.stop();
    sort();
    filter();
    buildFolders();
    countTags();
    emit papersChanged();
}

void Shelf::update(const QList<Paper> &papers) {
    bool grew = false;
    for (const Paper &paper : papers) {
        const auto row = m_rows.constFind(paper.path);
        if (row == m_rows.constEnd()) {
            m_rows.insert(paper.path, int(m_papers.size()));
            m_papers.append(paper);
            m_papers.last().tags = m_tagsByPath.value(paper.path);
            m_haystacks.append(haystack(paper));
            grew = true;
            continue;
        }
        Paper &old = m_papers[*row];
        Paper next = paper;
        next.tags = old.tags;
        if (old.opened > next.opened) {
            next.opened = old.opened;
            next.page = old.page;
        }
        const bool shown = old.title != next.title || old.author != next.author || old.modified != next.modified ||
                           old.pages != next.pages || old.locked != next.locked || old.unreadable != next.unreadable ||
                           old.bytes != next.bytes || old.year != next.year;
        old = next;
        m_haystacks[*row] = haystack(next);
        grew = grew || shown;
    }
    if (grew)
        changed();
}

void Shelf::remove(const QStringList &paths) {
    const QSet<QString> gone(paths.begin(), paths.end());
    QList<Paper> kept;
    for (const Paper &paper : std::as_const(m_papers))
        if (!gone.contains(paper.path))
            kept.append(paper);
    replace(kept);
}

void Shelf::rename(const QList<Move> &moves) {
    QList<Paper> papers = m_papers;
    m_moved.clear();
    for (const Move &move : moves) {
        const auto row = m_rows.constFind(move.from);
        if (row == m_rows.constEnd())
            continue;
        papers[*row].path = move.to;
        m_tagsByPath.insert(move.to, m_tagsByPath.take(move.from));
        m_moved.insert(move.from, move.to);
    }
    if (!m_moved.isEmpty())
        replace(papers);
}

void Shelf::setReading(const QString &path, int page, qint64 opened) {
    const auto row = m_rows.constFind(path);
    if (row == m_rows.constEnd())
        return;
    m_papers[*row].page = page;
    m_papers[*row].opened = opened;
    if (m_sort == "opened" || m_view == "reading") {
        changed();
        return;
    }
    if (const int shown = rowOf(path); shown >= 0)
        emit dataChanged(index(shown), index(shown), {Page, Opened});
    emit papersChanged();
}

void Shelf::setDetails(const QString &path, const QString &title, const QString &author, int year) {
    const Paper *found = paper(path);
    if (!found)
        return;
    Paper next = *found;
    next.title = title;
    next.author = author;
    next.year = year;
    update({next});
}

void Shelf::changed() {
    if (!m_settle.isActive())
        m_settle.start();
}

void Shelf::sort() {
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    m_order.resize(m_papers.size());
    std::iota(m_order.begin(), m_order.end(), 0);
    auto byText = [&](auto &&text, bool blanksLast) {
        QList<QCollatorSortKey> keys;
        QList<bool> blank;
        keys.reserve(m_papers.size());
        for (const Paper &paper : std::as_const(m_papers)) {
            const QString value = text(paper);
            blank.append(blanksLast && value.isEmpty());
            keys.append(collator.sortKey(value));
        }
        std::stable_sort(m_order.begin(), m_order.end(), [&](int a, int b) {
            if (blank[a] != blank[b])
                return bool(blank[b]);
            const int order = keys[a].compare(keys[b]);
            return m_descending ? order > 0 : order < 0;
        });
    };
    auto byNumber = [&](auto &&number) {
        std::stable_sort(m_order.begin(), m_order.end(), [&](int a, int b) {
            const auto first = number(m_papers[a]);
            const auto second = number(m_papers[b]);
            if ((first == 0) != (second == 0))
                return second == 0;
            return m_descending ? first > second : first < second;
        });
    };
    if (m_sort == "title")
        byText([](const Paper &p) { return p.shownTitle(); }, false);
    else if (m_sort == "author")
        byText([](const Paper &p) { return p.author; }, true);
    else if (m_sort == "name")
        byText([](const Paper &p) { return p.fileName(); }, false);
    else if (m_sort == "year")
        byNumber([](const Paper &p) { return qint64(p.year); });
    else if (m_sort == "size")
        byNumber([](const Paper &p) { return p.bytes; });
    else if (m_sort == "pages")
        byNumber([](const Paper &p) { return qint64(p.pages); });
    else if (m_sort == "modified")
        byNumber([](const Paper &p) { return p.modified; });
    else if (m_sort == "added")
        byNumber([](const Paper &p) { return p.added; });
    else if (m_sort == "opened")
        byNumber([](const Paper &p) { return p.opened; });
    else
        byText([](const Paper &p) { return p.path; }, false);
}

void Shelf::filter() {
    const PaperQuery query = PaperQuery::parse(m_query);
    const qint64 since = QDateTime::currentSecsSinceEpoch() - qint64(m_recentDays) * 86400;
    const QString inside = m_folder.isEmpty() ? QString() : m_folder + '/';
    const bool textOnly = !query.text.isEmpty();
    PaperQuery fields = query;
    fields.terms.removeIf([](const PaperQuery::Term &term) { return term.field.isEmpty(); });
    QList<int> visible;
    for (const int row : std::as_const(m_order)) {
        const Paper &paper = m_papers[row];
        if ((m_view == "reading" && !(paper.page > 1 && paper.page < paper.pages)) || (m_view == "recent" && paper.added <= since) ||
            (m_view == "problems" && !paper.locked && !paper.unreadable))
            continue;
        if (!inside.isEmpty() && !paper.path.startsWith(inside))
            continue;
        const bool hit = m_hits.contains(paper.path);
        if (textOnly ? hit && query.matches(paper, m_haystacks[row])
                     : query.matches(paper, m_haystacks[row]) || (hit && fields.matches(paper, {})))
            visible.append(row);
    }
    if (visible == m_visible) {
        if (!m_visible.isEmpty())
            emit dataChanged(index(0), index(int(m_visible.size()) - 1));
    } else {
        beginResetModel();
        m_visible = std::move(visible);
        endResetModel();
    }
    emit filtered();
}

void Shelf::setView(const QString &view) {
    if (m_view == view && m_folder.isEmpty())
        return;
    m_view = view;
    m_folder.clear();
    emit filterChanged();
    filter();
}

void Shelf::setFolder(const QString &folder) {
    if (m_folder == folder)
        return;
    m_folder = folder;
    m_view = "all";
    emit filterChanged();
    filter();
}

void Shelf::setQuery(const QString &query) {
    if (m_query == query)
        return;
    m_query = query;
    const PaperQuery parsed = PaperQuery::parse(query);
    m_textQuery = parsed.text.isEmpty() ? parsed.words : parsed.text;
    m_hits.clear();
    m_searching = m_textQuery.size() > 1;
    emit filterChanged();
    filter();
    if (m_searching)
        emit textWanted(m_textQuery);
}

void Shelf::setTextHits(const QString &query, const QList<TextHit> &hits) {
    if (query != m_textQuery)
        return;
    m_searching = false;
    for (const TextHit &hit : hits)
        m_hits.insert(hit.path, hit);
    filter();
}

void Shelf::setSort(const QString &order, bool descending) {
    if (m_sort == order && m_descending == descending)
        return;
    m_sort = order;
    m_descending = descending;
    sort();
    filter();
}

void Shelf::setRecentDays(int days) {
    if (m_recentDays == days)
        return;
    m_recentDays = days;
    filter();
    emit papersChanged();
}

void Shelf::setRoots(const QStringList &roots, const QStringList &missing) {
    if (m_roots == roots && m_missing == missing)
        return;
    for (const QString &root : roots)
        if (!m_roots.contains(root))
            m_open.insert(root);
    m_roots = roots;
    m_missing = missing;
    buildFolders();
}

void Shelf::buildFolders() {
    QHash<QString, int> counts;
    QHash<QString, QSet<QString>> children;
    for (const Paper &paper : std::as_const(m_papers)) {
        QString folder = paper.folder();
        while (true) {
            ++counts[folder];
            if (folder == paper.root || folder.size() <= paper.root.size())
                break;
            const QString above = folder.section('/', 0, -2);
            children[above].insert(folder);
            folder = above;
        }
    }
    QCollator collator;
    collator.setNumericMode(true);
    QVariantList out;
    auto add = [&](auto &&self, const QString &path, int depth) -> void {
        QStringList inner(children[path].begin(), children[path].end());
        out.append(QVariantMap{{"path", path},
                               {"name", path.section('/', -1)},
                               {"depth", depth},
                               {"count", counts.value(path)},
                               {"children", !inner.isEmpty()},
                               {"open", m_open.contains(path)},
                               {"missing", m_missing.contains(path)},
                               {"root", depth == 0}});
        if (!m_open.contains(path))
            return;
        std::sort(inner.begin(), inner.end(), collator);
        for (const QString &child : std::as_const(inner))
            self(self, child, depth + 1);
    };
    for (const QString &root : std::as_const(m_roots))
        add(add, root, 0);
    if (out == m_folders)
        return;
    m_folders = out;
    emit foldersChanged();
}

void Shelf::setTags(const QStringList &names, const QHash<QString, QStringList> &byPath) {
    m_tagNames = names;
    m_tagsByPath = byPath;
    for (Paper &paper : m_papers)
        paper.tags = byPath.value(paper.path);
    filter();
    countTags();
    emit papersChanged();
}

void Shelf::countTags() {
    QHash<QString, int> counts;
    for (const Paper &paper : std::as_const(m_papers))
        for (const QString &tag : paper.tags)
            ++counts[tag];
    QStringList names = m_tagNames;
    std::stable_sort(names.begin(), names.end(), [&](const QString &a, const QString &b) { return counts.value(a) > counts.value(b); });
    QVariantList out;
    for (const QString &name : std::as_const(names))
        out.append(QVariantMap{{"name", name}, {"count", counts.value(name)}});
    if (out == m_tags)
        return;
    m_tags = out;
    emit tagsChanged();
}

void Shelf::toggleFolder(const QString &path) {
    if (!m_open.remove(path))
        m_open.insert(path);
    buildFolders();
}

void Shelf::clear() {
    m_view = "all";
    m_folder.clear();
    m_query.clear();
    m_textQuery.clear();
    m_hits.clear();
    m_searching = false;
    emit filterChanged();
    filter();
}

QVariantList Shelf::find(const QString &query, int limit) const {
    const PaperQuery wanted = PaperQuery::parse(query);
    QList<QPair<int, int>> ranked;
    const QString first = folded(query.trimmed());
    for (const int row : m_order) {
        if (!wanted.matches(m_papers[row], m_haystacks[row]))
            continue;
        const QString title = folded(m_papers[row].shownTitle());
        const int rank = first.isEmpty() ? 0 : title.startsWith(first) ? 0 : title.contains(first) ? 1 : 2;
        ranked.append({rank, row});
    }
    if (first.isEmpty())
        std::stable_sort(ranked.begin(), ranked.end(),
                         [this](auto a, auto b) { return m_papers[a.second].opened > m_papers[b.second].opened; });
    else
        std::stable_sort(ranked.begin(), ranked.end(), [](auto a, auto b) { return a.first < b.first; });
    QVariantList out;
    for (const auto &[rank, row] : ranked.first(std::min<qsizetype>(limit, ranked.size())))
        out.append(QVariantMap{{"path", m_papers[row].path},
                               {"title", m_papers[row].shownTitle()},
                               {"author", m_papers[row].author},
                               {"folder", m_papers[row].folder()}});
    return out;
}
