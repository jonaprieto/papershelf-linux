#include "images.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSaveFile>

#include <functional>
#include <list>
#include <memory>

#include "pdf.h"

namespace {

QMutex passwordLock;
QStringList passwordList;

class Response : public QQuickImageResponse, public QRunnable {
public:
    explicit Response(std::function<QImage()> work) : m_work(std::move(work)) { setAutoDelete(false); }

    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }
    QString errorString() const override { return m_image.isNull() && !m_cancelled ? QStringLiteral("nothing to show") : QString(); }
    void cancel() override { m_cancelled = true; }

    void run() override {
        if (!m_cancelled)
            m_image = m_work();
        emit finished();
    }

private:
    std::function<QImage()> m_work;
    QImage m_image;
    std::atomic<bool> m_cancelled = false;
};

QImage drawPage(const QString &path, const QString &revision, int page, double scale) {
    struct Open {
        QString path;
        QString revision;
        std::unique_ptr<PdfFile> file;
    };
    thread_local std::list<Open> recent;
    auto found = std::find_if(recent.begin(), recent.end(), [&](const Open &open) { return open.path == path; });
    if (found != recent.end() && found->revision != revision) {
        recent.erase(found);
        found = recent.end();
    }
    if (found == recent.end()) {
        auto file = std::make_unique<PdfFile>();
        if (!file->open(path, Passwords::all()))
            return {};
        recent.push_front({path, revision, std::move(file)});
        if (recent.size() > 3)
            recent.pop_back();
    } else {
        recent.splice(recent.begin(), recent, found);
    }
    PdfFile &file = *recent.front().file;
    return page >= 0 && page < file.pageCount() ? file.render(page, scale) : QImage();
}

} // namespace

QStringList Passwords::all() {
    const QMutexLocker guard(&passwordLock);
    return passwordList;
}

void Passwords::set(const QStringList &passwords) {
    const QMutexLocker guard(&passwordLock);
    passwordList = passwords;
}

PageImages::PageImages(int threads) {
    m_pool.setMaxThreadCount(threads);
    m_pool.setExpiryTimeout(-1);
}

PageImages::~PageImages() {
    m_pool.clear();
    m_pool.waitForDone();
}

QImage PageImages::coloured(QImage image, const QString &colour) {
    if (image.isNull() || colour == "normal")
        return image;
    if (colour == "night") {
        for (int y = 0; y < image.height(); ++y) {
            auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                const auto [least, most] = std::minmax({qRed(line[x]), qGreen(line[x]), qBlue(line[x])});
                const int shift = 255 - least - most;
                line[x] = qRgb(qRed(line[x]) + shift, qGreen(line[x]) + shift, qBlue(line[x]) + shift);
            }
        }
        return image;
    }
    const bool sepia = colour == "sepia";
    const int red = sepia ? 250 : 107;
    const int green = sepia ? 237 : 102;
    const int blue = sepia ? 209 : 92;
    for (int y = 0; y < image.height(); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x)
            line[x] = qRgb(qRed(line[x]) * red / 255, qGreen(line[x]) * green / 255, qBlue(line[x]) * blue / 255);
    }
    return image;
}

QQuickImageResponse *PageImages::requestImageResponse(const QString &id, const QSize &) {
    const QString revision = id.section('/', 0, 0);
    const int page = id.section('/', 1, 1).toInt();
    const double scale = id.section('/', 2, 2).toDouble();
    const QString colour = id.section('/', 3, 3);
    const QString path = QString::fromUtf8(QByteArray::fromPercentEncoding(id.section('/', 4).toUtf8()));
    auto *response = new Response([=] { return coloured(drawPage(path, revision, page, scale), colour); });
    m_pool.start(response, scale < 0.4 ? -1 : ++m_turn);
    return response;
}

CoverImages::CoverImages(const QString &folder) : m_folder(folder) {
    QDir().mkpath(folder);
    m_pool.setMaxThreadCount(std::clamp(QThread::idealThreadCount() / 2, 2, 6));
}

CoverImages::~CoverImages() {
    m_pool.clear();
    m_pool.waitForDone();
}

QString CoverImages::fileFor(const QString &folder, const QString &path, const QString &stamp) {
    const QByteArray key = QCryptographicHash::hash((path + '\n' + stamp).toUtf8(), QCryptographicHash::Sha1).toHex();
    return folder + '/' + QString::fromLatin1(key) + ".jpg";
}

QImage CoverImages::cover(const QString &folder, const QString &path, const QString &stamp) {
    const QString saved = fileFor(folder, path, stamp);
    QImage image(saved);
    if (!image.isNull())
        return image;
    PdfFile file;
    if (!file.open(path, Passwords::all()))
        return {};
    const QSizeF size = file.pageSize(0);
    image = file.render(0, 420 / std::max(size.width(), size.height() * 0.7));
    if (!image.isNull() && !file.isEncrypted()) {
        QSaveFile out(saved);
        out.setDirectWriteFallback(false);
        if (out.open(QIODevice::WriteOnly) && image.save(&out, "JPG", 86))
            out.commit();
    }
    return image;
}

QQuickImageResponse *CoverImages::requestImageResponse(const QString &id, const QSize &) {
    const QString stamp = id.section('/', 0, 0);
    const QString path = QString::fromUtf8(QByteArray::fromPercentEncoding(id.section('/', 1).toUtf8()));
    auto *response = new Response([this, path, stamp] { return cover(m_folder, path, stamp); });
    m_pool.start(response, ++m_turn);
    return response;
}
