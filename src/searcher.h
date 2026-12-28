#pragma once

#include <QObject>

#include <atomic>
#include <memory>

#include "library.h"

// Looks for words inside every paper, on its own thread and connection.
class Searcher : public QObject {
    Q_OBJECT

public:
    explicit Searcher(const QString &libraryPath) : m_path(libraryPath) {}
    std::atomic<int> latest = 0;
    std::atomic<int> latestLook = 0;

public slots:
    void search(const QString &query, int serial);
    void look(const QString &query, int serial);

signals:
    void found(const QString &query, const QList<TextHit> &hits);
    void seen(const QString &query, const QList<TextHit> &hits);

private:
    QString m_path;
    std::unique_ptr<Library> m_library;
};
