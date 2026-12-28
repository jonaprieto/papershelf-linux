#include "duplicates.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QThreadPool>

#include <algorithm>
#include <map>

#include "naming.h"
#include "pdf.h"

namespace {

constexpr int tellEvery = 16;

constexpr qsizetype leastText = 240;

const QRegularExpression &numberAtEnd() {
    static const QRegularExpression number("[-_][2-9]$");
    return number;
}

QString stemOf(const QString &fileName) { return fileName.endsWith(".pdf", Qt::CaseInsensitive) ? fileName.chopped(4) : fileName; }

} // namespace

QList<Move> Twins::spares() const {
    QList<Move> out;
    for (const Paper &paper : papers)
        if (paper.path != keeper().path)
            out.append({paper.path, keeper().path});
    return out;
}

namespace Copies {

QString digest(const QString &path, const std::atomic<bool> &stop) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray part(1 << 20, Qt::Uninitialized);
    while (!stop) {
        const qint64 size = file.read(part.data(), part.size());
        if (size < 0)
            return {};
        if (size == 0)
            return QString::fromLatin1(hash.result().toHex());
        hash.addData(QByteArrayView(part.constData(), size));
    }
    return {};
}

int marks(const QString &path) {
    PdfFile file;
    return file.open(path) ? int(file.marks(false).size()) : 0;
}

QString nameKey(const QString &fileName, bool numbered) {
    static const QRegularExpression marker("(?:\\s*\\(\\d{1,2}\\)|[-_ ]+(?:copy|copia)(?:[-_ ]*\\d{1,2})?)$",
                                           QRegularExpression::CaseInsensitiveOption);
    const QString stem = Naming::withoutDate(stemOf(fileName)).remove(numbered ? numberAtEnd() : marker);
    if (Naming::saysNothing(stem))
        return {};
    QString key;
    for (const QChar c : stem.toLower())
        if (c.isLetterOrNumber())
            key += c;
    return key.size() < 4 ? QString() : key;
}

QString textKey(const QString &markdown) {
    static const QRegularExpression heading("^## Page (\\d+)$", QRegularExpression::MultilineOption);
    QString text = markdown;
    for (auto found = heading.globalMatch(markdown); found.hasNext();) {
        const auto match = found.next();
        if (match.captured(1).toInt() > 3) {
            text.truncate(match.capturedStart());
            break;
        }
    }
    text.remove(heading);
    QString key;
    key.reserve(text.size());
    for (const QChar c : std::as_const(text))
        if (c.isLetterOrNumber())
            key += c.toLower();
    return key.size() < leastText ? QString()
                                  : QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256).toHex());
}

namespace {

class Finder {
public:
    Finder(const QList<Paper> &papers, const Marks &marks, const QSet<QString> &dismissed, const std::atomic<bool> &stop)
        : m_papers(papers), m_marks(marks), m_dismissed(dismissed), m_stop(stop) {}

    void bySize(const Progress &progress) {
        std::map<qint64, QList<Paper>> sizes;
        for (const Paper &paper : m_papers)
            if (paper.bytes > 0)
                sizes[paper.bytes].append(paper);
        std::erase_if(sizes, [](const auto &entry) { return entry.second.size() < 2; });
        QList<Paper> alike;
        for (const auto &[size, members] : sizes)
            alike.append(members);
        Groups groups;
        for (int done = 0; done < alike.size() && !m_stop; ++done) {
            groups[digest(alike[done].path, m_stop)].append(alike[done]);
            if (progress && (done + 1) % tellEvery == 0)
                progress(done + 1, int(alike.size()));
        }
        collect(Twins::SameBytes, {}, groups);
    }

    void byText(const Text &text) {
        Groups groups;
        for (const Paper &paper : m_papers) {
            if (m_stop)
                return;
            if (paper.pages > 0 && paper.indexed && !m_claimed.contains(paper.path))
                if (const QString key = textKey(text(paper.path)); !key.isEmpty())
                    groups[QString::number(paper.pages) + ':' + key].append(paper);
        }
        collect(Twins::SameText, "text:", groups);
    }

    void byName() {
        QSet<QString> names;
        for (const Paper &paper : m_papers)
            if (!m_claimed.contains(paper.path))
                names.insert(nameKey(paper.fileName()));
        Groups groups;
        for (const Paper &paper : m_papers) {
            if (m_claimed.contains(paper.path))
                continue;
            const QString first = numberAtEnd().match(stemOf(paper.fileName())).hasMatch() ? nameKey(paper.fileName(), true) : QString();
            groups[!first.isEmpty() && names.contains(first) ? first : nameKey(paper.fileName())].append(paper);
        }
        collect(Twins::SameName, "name:", groups);
    }

    QList<Twins> found() {
        std::ranges::stable_sort(m_found, {},
                                 [](const Twins &twins) { return std::pair(twins.kind, twins.keeper().shownTitle().toCaseFolded()); });
        return m_found;
    }

private:
    using Groups = std::map<QString, QList<Paper>>;

    void collect(Twins::Kind kind, const QString &prefix, const Groups &groups) {
        for (const auto &[key, members] : groups) {
            if (key.isEmpty() || members.size() < 2)
                continue;
            for (const Paper &paper : members)
                m_claimed.insert(paper.path);
            if (!m_dismissed.contains(prefix + key))
                m_found.append(ranked({prefix + key, kind, members, {}, 0}));
        }
    }

    Twins ranked(Twins twins) const {
        if (twins.kind != Twins::SameBytes)
            for (const Paper &paper : std::as_const(twins.papers))
                twins.marks[paper.path] = m_stop ? 0 : m_marks(paper.path);
        std::ranges::sort(twins.papers, {}, [&](const Paper &paper) {
            return std::tuple(-twins.marks.value(paper.path), -paper.tags.size(), -paper.bytes, paper.fileName().size(), paper.added,
                              paper.path);
        });
        return twins;
    }

    const QList<Paper> &m_papers;
    const Marks &m_marks;
    const QSet<QString> &m_dismissed;
    const std::atomic<bool> &m_stop;
    QSet<QString> m_claimed;
    QList<Twins> m_found;
};

} // namespace

QList<Twins> find(const QList<Paper> &papers, const Text &text, const Marks &marks, const QSet<QString> &dismissed,
                  const std::atomic<bool> &stop, const Progress &progress) {
    Finder finder(papers, marks, dismissed, stop);
    finder.bySize(progress);
    finder.byText(text);
    if (stop)
        return {};
    finder.byName();
    return finder.found();
}

} // namespace Copies

Duplicates::Duplicates(const QString &libraryPath, Library &library, Shelf &shelf, QObject *parent)
    : QAbstractListModel(parent), m_libraryPath(libraryPath), m_library(library), m_shelf(shelf),
      m_stop(std::make_shared<std::atomic<bool>>(false)) {}

Duplicates::~Duplicates() { *m_stop = true; }

QHash<int, QByteArray> Duplicates::roleNames() const {
    return {{Id, "groupId"}, {Kind, "kind"}, {Title, "title"}, {Files, "files"}, {Keeper, "keeper"}};
}

QVariant Duplicates::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_groups.size())
        return {};
    const Twins &group = m_groups[index.row()];
    const Paper &keeper = group.keeper();
    switch (role) {
    case Id:
        return group.id;
    case Kind:
        return QStringList{"bytes", "text", "name"}[group.kind];
    case Title:
        return keeper.shownTitle();
    case Keeper:
        return keeper.path;
    case Files: {
        QVariantList out;
        for (const Paper &paper : group.papers)
            out.append(QVariantMap{
                {"path", paper.path},
                {"name", paper.fileName()},
                {"folder", paper.folder()},
                {"size", double(paper.bytes)},
                {"pages", paper.pages},
                {"title", paper.title},
                {"author", paper.author},
                {"tags", paper.tags},
                {"locked", paper.locked},
                {"broken", paper.unreadable},
                {"stamp", QString::number(paper.modified)},
                {"marks", group.marks.value(paper.path, -1)},
                {"changed", QLocale().toString(QDateTime::fromMSecsSinceEpoch(paper.modified / 1000000), QLocale::ShortFormat)}});
        return out;
    }
    default:
        return {};
    }
}

int Duplicates::spares() const {
    int out = 0;
    for (const Twins &group : m_groups)
        out += int(group.papers.size()) - 1;
    return out;
}

int Duplicates::identical() const {
    int out = 0;
    for (const Twins &group : m_groups)
        out += group.kind == Twins::SameBytes ? int(group.papers.size()) - 1 : 0;
    return out;
}

double Duplicates::reclaimable() const {
    double out = 0;
    for (const Twins &group : m_groups) {
        for (const Paper &paper : group.papers)
            out += double(paper.bytes);
        out -= double(group.keeper().bytes);
    }
    return out;
}

void Duplicates::stop() {
    *m_stop = true;
    m_stop = std::make_shared<std::atomic<bool>>(false);
    m_working = false;
    emit changed();
}

void Duplicates::look() {
    stop();
    m_working = true;
    m_done = 0;
    m_total = 0;
    const QStringList dismissed = m_library.dismissedDuplicates();
    m_dismissed = int(dismissed.size());
    emit changed();
    QThreadPool::globalInstance()->start(
        [this, papers = m_shelf.papers(), ignored = QSet<QString>(dismissed.begin(), dismissed.end()), stop = m_stop] {
            Library library(m_libraryPath);
            const QList<Twins> found = Copies::find(
                papers, [&](const QString &path) { return library.textOf(path, Copies::openingLength); }, Copies::marks, ignored, *stop,
                [this, stop](int done, int total) {
                    QMetaObject::invokeMethod(this, [this, stop, done, total] {
                        if (*stop)
                            return;
                        m_done = done;
                        m_total = total;
                        emit changed();
                    });
                });
            QMetaObject::invokeMethod(this, [this, stop, found] {
                if (*stop)
                    return;
                beginResetModel();
                m_groups = found;
                endResetModel();
                m_working = false;
                emit changed();
            });
        });
}

void Duplicates::keep(int row, const QString &path) {
    if (row < 0 || row >= m_groups.size())
        return;
    Twins &group = m_groups[row];
    const auto wanted = std::ranges::find(group.papers, path, &Paper::path);
    if (wanted == group.papers.end() || wanted - group.papers.begin() == group.kept)
        return;
    group.kept = wanted - group.papers.begin();
    emit dataChanged(index(row), index(row));
    emit changed();
}

void Duplicates::send(const QList<Move> &spares) {
    QList<Move> out;
    for (const Move &spare : spares)
        if (QFileInfo(spare.to).isFile())
            out.append(spare);
    if (out.size() < spares.size())
        emit message(tr("A copy to keep is no longer there, so its duplicates were left alone. Look again."));
    if (!out.isEmpty())
        emit unwanted(out);
}

void Duplicates::trash(int row, const QString &path) {
    if (row < 0 || row >= m_groups.size())
        return;
    QList<Move> spares = m_groups[row].spares();
    spares.removeIf([&](const Move &spare) { return spare.from != path; });
    send(spares);
}

void Duplicates::trashOthers(int row) {
    if (row >= 0 && row < m_groups.size())
        send(m_groups[row].spares());
}

void Duplicates::trashIdentical() {
    QList<Move> spares;
    for (const Twins &group : std::as_const(m_groups))
        if (group.kind == Twins::SameBytes)
            spares.append(group.spares());
    send(spares);
}

void Duplicates::dismiss(int row) {
    if (row < 0 || row >= m_groups.size())
        return;
    if (!m_library.dismissDuplicates(m_groups[row].id)) {
        emit message(tr("The library could not be updated: %1").arg(m_library.error()));
        return;
    }
    beginRemoveRows({}, row, row);
    m_groups.removeAt(row);
    endRemoveRows();
    ++m_dismissed;
    emit changed();
}

void Duplicates::askAgain() {
    m_library.forgetDismissed();
    look();
}

void Duplicates::forget(const QStringList &paths) {
    const QSet<QString> gone(paths.begin(), paths.end());
    for (int row = int(m_groups.size()) - 1; row >= 0; --row) {
        QList<Paper> &papers = m_groups[row].papers;
        const QString keeper = m_groups[row].keeper().path;
        if (papers.removeIf([&](const Paper &paper) { return gone.contains(paper.path); }) == 0)
            continue;
        if (papers.size() > 1) {
            const auto still = std::ranges::find(papers, keeper, &Paper::path);
            m_groups[row].kept = still == papers.end() ? 0 : still - papers.begin();
            emit dataChanged(index(row), index(row));
            continue;
        }
        beginRemoveRows({}, row, row);
        m_groups.removeAt(row);
        endRemoveRows();
    }
    emit changed();
}

void Duplicates::arrived(const QList<Paper> &papers) {
    QList<QPair<QString, QStringList>> pairs;
    for (const Paper &paper : papers) {
        QStringList twins;
        for (const Paper &other : m_shelf.papers())
            if (other.bytes == paper.bytes && other.path != paper.path)
                twins.append(other.path);
        if (!twins.isEmpty())
            pairs.append({paper.path, twins});
    }
    if (pairs.isEmpty())
        return;
    const QStringList dismissed = m_library.dismissedDuplicates();
    QThreadPool::globalInstance()->start([this, pairs, dismissed] {
        const std::atomic<bool> stop = false;
        for (const auto &[path, twins] : pairs) {
            const QString mine = Copies::digest(path, stop);
            const auto twin =
                std::ranges::find_if(twins, [&](const QString &other) { return !mine.isEmpty() && Copies::digest(other, stop) == mine; });
            if (twin == twins.end() || dismissed.contains(mine))
                continue;
            QMetaObject::invokeMethod(this, [this, path = path, other = *twin] { emit twinArrived(path, other); });
            return;
        }
    });
}
