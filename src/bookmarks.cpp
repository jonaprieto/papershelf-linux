#include "bookmarks.h"

Bookmarks::Bookmarks(Library &library, Tabs &tabs, QObject *parent) : QObject(parent), m_library(library), m_tabs(tabs) {
    connect(&tabs, &Tabs::currentChanged, this, &Bookmarks::reload);
}

void Bookmarks::reload() {
    m_all.clear();
    if (const Document *document = m_tabs.current(); document && m_library.isOpen())
        for (const Bookmark &bookmark : m_library.bookmarks(document->path()))
            m_all.append(QVariantMap{{"id", bookmark.id}, {"page", bookmark.page - 1}, {"label", bookmark.label}});
    emit changed();
}

void Bookmarks::toggle() {
    Document *document = m_tabs.current();
    if (!document || !document->ready())
        return;
    for (const QVariant &bookmark : std::as_const(m_all)) {
        if (bookmark.toMap()["page"].toInt() == document->page()) {
            remove(bookmark.toMap()["id"].toLongLong());
            return;
        }
    }
    if (!m_library.addBookmark(document->path(), document->page() + 1, tr("Page %1").arg(document->pageLabel(document->page()))))
        emit message(tr("The bookmark was not saved: %1").arg(m_library.error()));
    reload();
}

void Bookmarks::rename(qint64 id, const QString &label) {
    if (!label.trimmed().isEmpty())
        m_library.renameBookmark(id, label.trimmed());
    reload();
}

void Bookmarks::remove(qint64 id) {
    m_library.removeBookmark(id);
    reload();
}
