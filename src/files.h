#pragma once

#include <QList>
#include <QMutex>
#include <QString>

struct Move {
    QString from;
    QString to;
};

// What happens to the user's files on disk. A move never replaces a file, and
// a paper's notes file goes where the paper goes.
namespace Files {

QMutex &changing();
bool same(const QString &a, const QString &b);
bool free(const QString &from, const QString &to);
QString move(const QString &from, const QString &to);
QString trash(const QString &path);
QString canonical(const QString &path);
QString write(const QString &path, const QByteArray &bytes);

} // namespace Files
