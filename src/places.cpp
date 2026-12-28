#include "places.h"

#include <QCryptographicHash>
#include <QStandardPaths>

Places Places::standard() {
    auto at = [](QStandardPaths::StandardLocation where) { return QStandardPaths::writableLocation(where) + "/papershelf"; };
    return {at(QStandardPaths::GenericDataLocation), at(QStandardPaths::GenericConfigLocation), at(QStandardPaths::GenericCacheLocation)};
}

QString Places::instance() const {
    return "papershelf-" + QString::fromLatin1(QCryptographicHash::hash(data.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
}
