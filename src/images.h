#pragma once

#include <QMutex>
#include <QQuickAsyncImageProvider>
#include <QStringList>
#include <QThreadPool>

#include <atomic>

// Passwords the render threads may try, shared with the rest of the app.
class Passwords {
public:
    static QStringList all();
    static void set(const QStringList &passwords);
};

// image://page/<revision>/<page>/<scale>/<colour>/<path>
class PageImages : public QQuickAsyncImageProvider {
public:
    explicit PageImages(int threads);
    ~PageImages() override;
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requested) override;
    static QImage coloured(QImage image, const QString &colour);

private:
    QThreadPool m_pool;
    std::atomic<int> m_turn = 0;
};

// image://cover/<stamp>/<path>, kept on disk once drawn.
class CoverImages : public QQuickAsyncImageProvider {
public:
    explicit CoverImages(const QString &folder);
    ~CoverImages() override;
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requested) override;

    static QString fileFor(const QString &folder, const QString &path, const QString &stamp);
    static QImage cover(const QString &folder, const QString &path, const QString &stamp);

private:
    QString m_folder;
    QThreadPool m_pool;
    std::atomic<int> m_turn = 0;
};
