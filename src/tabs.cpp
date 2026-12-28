#include "tabs.h"

#include <QDateTime>
#include <QFileInfo>

#include <algorithm>

namespace {

constexpr int pageDelay = 900;

}

Tabs::Tabs(Settings &settings, Highlighters &highlighters, Library &library, Shelf &shelf, QObject *parent)
    : QObject(parent), m_settings(settings), m_highlighters(highlighters), m_library(library), m_shelf(shelf) {}

void Tabs::restore() {
    if (!m_settings.value("restoreTabs").toBool())
        return;
    const QStringList second = m_settings.value("secondPane").toStringList();
    const QStringList shown = m_settings.value("shownTabs").toStringList();
    const QString last = m_settings.value("currentTab").toString();
    Document *wanted = nullptr;
    int first = 0;
    for (const QString &path : m_settings.value("openTabs").toStringList()) {
        if (!QFileInfo(path).isFile())
            continue;
        Document *document = makeDocument(path);
        m_tabs.append(document);
        const int pane = second.contains(path) ? 1 : 0;
        first += 1 - pane;
        if (shown.contains(path))
            m_shown[pane] = document;
        if (path == last)
            wanted = document;
    }
    m_split = first;
    arrange(wanted);
}

Document *Tabs::makeDocument(const QString &path) {
    auto *document = new Document(path, m_library.isOpen() ? m_library.documentAt(path) : QString(), m_settings, m_highlighters, this);
    if (const Paper *paper = m_shelf.paper(path))
        document->setTitle(paper->shownTitle());
    auto *pageTimer = new QTimer(document);
    pageTimer->setSingleShot(true);
    pageTimer->setInterval(pageDelay);
    connect(pageTimer, &QTimer::timeout, this, [this, document] { savePage(document); });
    connect(document, &Document::pageChanged, pageTimer, qOverload<>(&QTimer::start));
    connect(document, &Document::failed, this, &Tabs::message);
    connect(document, &Document::changedOnDisk, this, [this, document] {
        if (document == current())
            emit message(tr("Another program changed this paper, so it was read again."));
    });
    m_pageTimers[document] = pageTimer;
    emit opened(document);
    return document;
}

int Tabs::startPage(const QString &path) {
    return m_settings.value("rememberPage").toBool() && m_library.isOpen() ? std::max(0, m_library.readingPage(path) - 1) : 0;
}

void Tabs::savePage(Document *document) {
    if (!document->ready() || !m_library.isOpen() || !m_settings.value("rememberPage").toBool())
        return;
    m_library.saveReadingPage(document->path(), document->page() + 1, document->pageCount());
    m_shelf.setReading(document->path(), document->page() + 1, QDateTime::currentSecsSinceEpoch());
}

int Tabs::tabFor(const QString &path, int page, bool *isNew) {
    const QString real = Files::canonical(path);
    if (!QFileInfo(real).isFile()) {
        emit message(tr("%1 is no longer there.").arg(QFileInfo(path).fileName()));
        return -1;
    }
    for (int i = 0; i < m_tabs.size(); ++i)
        if (at(i)->path() == real)
            return i;
    *isNew = true;
    Document *document = makeDocument(real);
    document->start(page >= 0 ? page : startPage(real));
    const int index = m_split > 0 && m_pane == 0 ? m_split++ : int(m_tabs.size());
    m_tabs.insert(index, document);
    emit tabsChanged();
    return index;
}

void Tabs::open(const QString &path, int page, const QString &words) {
    bool isNew = false;
    const int index = tabFor(path, page, &isNew);
    if (index < 0)
        return;
    auto *document = at(index);
    setCurrentIndex(index);
    if (page >= 0 && !isNew)
        emit document->goTo(page, 0);
    if (!words.isEmpty())
        document->find(words);
}

void Tabs::openBeside(const QString &path) {
    bool isNew = false;
    const int index = tabFor(path, -1, &isNew);
    if (index < 0)
        return;
    const bool alone = m_split == 0 && (!m_shown[0] || m_shown[0] == m_tabs[index]);
    if (alone || paneOf(index) != m_pane)
        setCurrentIndex(index);
    else
        putBeside(index);
}

void Tabs::arrange(Document *wanted, bool tabsMoved) {
    emit panesChanging();
    if (m_split >= m_tabs.size())
        m_split = 0;
    m_current = wanted ? int(m_tabs.indexOf(wanted)) : -1;
    if (m_current >= 0)
        m_pane = paneOf(m_current);
    else if (m_split == 0)
        m_pane = 0;
    if (wanted)
        m_shown[m_pane] = wanted;
    if (m_split == 0)
        m_shown[1] = nullptr;
    for (int pane = 0; m_split > 0 && pane < 2; ++pane)
        if (const auto index = m_tabs.indexOf(m_shown[pane]); index < 0 || paneOf(int(index)) != pane)
            m_shown[pane] = static_cast<Document *>(m_tabs[pane == 0 ? 0 : m_split]);
    if (m_current >= 0)
        for (Document *document : m_shown)
            if (document)
                document->start(startPage(document->path()));
    if (tabsMoved)
        emit tabsChanged();
    emit currentChanged();
    remember();
}

void Tabs::setCurrentIndex(int index) {
    index = std::clamp(index, -1, int(m_tabs.size()) - 1);
    if (index != m_current)
        arrange(index < 0 ? nullptr : at(index), false);
}

void Tabs::step(int by) {
    const int from = m_pane == 0 ? 0 : m_split;
    const int count = (m_split > 0 && m_pane == 0 ? m_split : int(m_tabs.size())) - from;
    if (count == 0)
        return;
    const int at = m_current >= 0 ? m_current - from : by > 0 ? -1 : 0;
    setCurrentIndex(from + ((at + by) % count + count) % count);
}

Document *Tabs::neighbour(int index) const {
    const auto inPane = [&](int other) { return other >= 0 && other < m_tabs.size() && paneOf(other) == paneOf(index); };
    return inPane(index + 1) ? at(index + 1) : inPane(index - 1) ? at(index - 1) : nullptr;
}

Document *Tabs::takeTab(int index) {
    const int pane = paneOf(index);
    if (m_shown[pane] == m_tabs[index])
        m_shown[pane] = neighbour(index);
    const bool onLeft = index < m_split;
    if (onLeft)
        --m_split;
    if (onLeft && m_split == 0) {
        m_shown = {m_shown[1], nullptr};
        m_pane = 0;
    }
    return static_cast<Document *>(m_tabs.takeAt(index));
}

void Tabs::putBeside(int index) {
    if (index < 0 || index >= m_tabs.size())
        return;
    if (m_split == 0) {
        Document *left = m_shown[0];
        if (!left || left == m_tabs[index]) {
            toggleSplit();
            return;
        }
        Document *document = takeTab(index);
        m_split = int(m_tabs.size());
        m_tabs.append(document);
        arrange(document);
        return;
    }
    const bool second = paneOf(index) == 1;
    Document *document = takeTab(index);
    if (second && m_split > 0)
        m_tabs.insert(m_split++, document);
    else
        m_tabs.append(document);
    arrange(document);
}

void Tabs::toggleSplit() {
    if (m_split > 0) {
        joinPanes();
        return;
    }
    if (m_tabs.size() < 2) {
        emit message(tr("Open a second paper to read two side by side."));
        return;
    }
    Document *left = m_shown[0] ? m_shown[0] : static_cast<Document *>(m_tabs.first());
    Document *right = neighbour(int(m_tabs.indexOf(left)));
    m_tabs.removeOne(right);
    m_split = int(m_tabs.size());
    m_tabs.append(right);
    m_shown = {left, right};
    arrange(left);
}

void Tabs::joinPanes() {
    if (m_split == 0)
        return;
    Document *kept = m_shown[m_pane];
    if (m_pane == 1)
        std::rotate(m_tabs.begin(), m_tabs.begin() + m_split, m_tabs.end());
    m_split = 0;
    m_shown = {kept, nullptr};
    arrange(m_current >= 0 ? kept : nullptr);
}

void Tabs::otherPane() {
    if (m_split > 0)
        setCurrentIndex(int(m_tabs.indexOf(m_shown[1 - m_pane])));
}

void Tabs::settle(const QStringList &paths) {
    for (QObject *tab : std::as_const(m_tabs))
        if (auto *document = static_cast<Document *>(tab); paths.contains(document->path()))
            document->finish();
}

void Tabs::close(int index) {
    if (index < 0 || index >= m_tabs.size())
        return;
    Document *reading = current();
    const int pane = paneOf(index);
    Document *document = takeTab(index);
    if (reading == document)
        reading = m_shown[pane] ? m_shown[pane] : m_shown[0];
    arrange(reading);
    retire(document);
    document->deleteLater();
}

void Tabs::closeAll() {
    const QList<QObject *> tabs = std::exchange(m_tabs, {});
    m_shown = {};
    m_split = 0;
    arrange(nullptr);
    for (QObject *tab : tabs) {
        retire(static_cast<Document *>(tab));
        tab->deleteLater();
    }
}

void Tabs::remember() {
    const auto paths = [](const auto &documents) {
        QStringList out;
        for (QObject *tab : documents)
            if (tab)
                out.append(static_cast<Document *>(tab)->path());
        return out;
    };
    m_settings.set("openTabs", paths(m_tabs));
    m_settings.set("secondPane", m_split > 0 ? paths(m_tabs.mid(m_split)) : QStringList());
    m_settings.set("shownTabs", paths(m_shown));
    m_settings.set("currentTab", current() ? current()->path() : QString());
}

void Tabs::retire(Document *document) {
    Q_ASSERT(document);
    document->finish();
    if (m_pageTimers.take(document)->isActive())
        savePage(document);
    emit closing(document);
}

void Tabs::finishAll() {
    for (QObject *tab : std::as_const(m_tabs))
        retire(static_cast<Document *>(tab));
    qDeleteAll(std::exchange(m_tabs, {}));
}

void Tabs::follow(const QList<Move> &moves) {
    QHash<QString, QString> places;
    for (const Move &move : moves)
        places.insert(move.from, move.to);
    for (QObject *tab : std::as_const(m_tabs)) {
        auto *document = static_cast<Document *>(tab);
        if (const QString place = places.value(document->path()); !place.isEmpty())
            document->setPath(place);
    }
    retitle();
    remember();
}

void Tabs::closePapers(const QStringList &paths) {
    for (int index = int(m_tabs.size()) - 1; index >= 0; --index)
        if (paths.contains(at(index)->path()))
            close(index);
}

void Tabs::retitle() {
    for (QObject *tab : std::as_const(m_tabs)) {
        auto *document = static_cast<Document *>(tab);
        if (const Paper *paper = m_shelf.paper(document->path()))
            document->setTitle(paper->shownTitle());
    }
}

void Tabs::setTitle(const QString &path, const QString &title) {
    for (QObject *tab : std::as_const(m_tabs))
        if (auto *document = static_cast<Document *>(tab); document->path() == path)
            document->setTitle(title.isEmpty() ? QFileInfo(path).completeBaseName() : title);
}

void Tabs::reloadLocked() {
    for (QObject *tab : std::as_const(m_tabs))
        if (auto *document = static_cast<Document *>(tab); document->locked())
            document->reload();
}
