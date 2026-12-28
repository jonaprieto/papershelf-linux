#include "searcher.h"

#include <QSet>

void Searcher::search(const QString &query, int serial) {
    if (serial != latest)
        return;
    if (!m_library)
        m_library = std::make_unique<Library>(m_path);
    QList<TextHit> hits;
    if (m_library->isOpen()) {
        hits = m_library->searchText(query, 200);
        QSet<QString> shown;
        for (const TextHit &hit : std::as_const(hits))
            shown.insert(hit.path);
        for (const QString &path : m_library->pathsMatchingText(query))
            if (!shown.contains(path))
                hits.append(TextHit{path, {}, 0, {}});
    }
    emit found(query, hits);
}

void Searcher::look(const QString &query, int serial) {
    if (serial != latestLook)
        return;
    if (!m_library)
        m_library = std::make_unique<Library>(m_path);
    emit seen(query, m_library->isOpen() ? m_library->searchText(query, 8) : QList<TextHit>());
}
