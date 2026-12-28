#include "files.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>

#include "notes.h"

namespace {

struct Words {
    Q_DECLARE_TR_FUNCTIONS(Files)

public:
    static QString taken(const QString &path) { return tr("%1 is already there").arg(QFileInfo(path).fileName()); }
};

bool present(const QString &path) {
    struct stat st;
    return ::lstat(QFile::encodeName(path).constData(), &st) == 0;
}

QString place(const QString &from, const QString &to) {
    const QByteArray source = QFile::encodeName(from);
    const QByteArray target = QFile::encodeName(to);
    const bool ownName = Files::same(from, to);
    if (!ownName && ::renameat2(AT_FDCWD, source.constData(), AT_FDCWD, target.constData(), RENAME_NOREPLACE) == 0)
        return {};
    if (!ownName && errno != EINVAL)
        return errno == EEXIST ? Words::taken(to) : qt_error_string();
    if (!ownName && present(to))
        return Words::taken(to);
    return ::rename(source.constData(), target.constData()) == 0 ? QString() : qt_error_string();
}

} // namespace

namespace Files {

QMutex &changing() {
    static QMutex mutex;
    return mutex;
}

bool same(const QString &a, const QString &b) {
    struct stat one;
    struct stat other;
    return a.toCaseFolded() == b.toCaseFolded() && ::lstat(QFile::encodeName(a).constData(), &one) == 0 &&
           ::lstat(QFile::encodeName(b).constData(), &other) == 0 && one.st_ino == other.st_ino && one.st_dev == other.st_dev;
}

bool free(const QString &from, const QString &to) {
    const QString notes = Notes::sidecarPath(from);
    const QString newNotes = Notes::sidecarPath(to);
    return (!present(to) || same(from, to)) && (notes == newNotes || !present(newNotes) || same(notes, newNotes));
}

QString move(const QString &from, const QString &to) {
    if (!free(from, to))
        return Words::taken(to);
    const QMutexLocker locker(&changing());
    if (const QString error = place(from, to); !error.isEmpty())
        return error;
    const QString notes = Notes::sidecarPath(from);
    if (notes == Notes::sidecarPath(to) || !present(notes))
        return {};
    const QString error = place(notes, Notes::sidecarPath(to));
    if (!error.isEmpty())
        place(to, from);
    return error;
}

QString trash(const QString &path) {
    const QMutexLocker locker(&changing());
    QFile file(path);
    if (!file.moveToTrash())
        return file.errorString();
    if (const QString notes = Notes::sidecarPath(path); Notes::isOurs(notes))
        QFile::moveToTrash(notes);
    return {};
}

qint64 modified(const struct stat &info) { return qint64(info.st_mtim.tv_sec) * 1'000'000'000 + info.st_mtim.tv_nsec; }

QString canonical(const QString &path) {
    const QString real = QFileInfo(path).canonicalFilePath();
    return real.isEmpty() ? QFileInfo(path).absoluteFilePath() : real;
}

QString write(const QString &path, const QByteArray &bytes) {
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit() ? QString() : file.errorString();
}

} // namespace Files
