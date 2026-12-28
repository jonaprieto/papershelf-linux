#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include "library.h"
#include "settings.h"

struct NameStyle {
    QString pattern;
    QString letters = "lower";
    QString separator = "keep";
    bool noSymbols = false;
    bool noAccents = false;
    bool ascii = false;
    bool noArticles = false;
    int longest = 0;
    bool folderDate = true;
    bool metadataDate = true;
    bool fileDate = false;

    static NameStyle from(const Settings &settings);
};

struct NewName {
    QString path;
    QString to;
    QStringList missing;
    bool guessedYear = false;
    QString problem;
};

// File names made from what the library knows of a paper. A pattern is text
// with fields in brackets, [author:surname]-[year]-[title:max60], as in the
// Mac app.
namespace Naming {

QStringList fields();
QStringList unknown(const QString &pattern);
QString withoutAccents(const QString &text);
QString withoutDate(const QString &stem, QString *date = nullptr);
bool saysNothing(const QString &stem);
QString safe(const QString &name);
NewName propose(const Paper &paper, const QString &bibtex, const NameStyle &style, int copy = 1);
QList<NewName> plan(const QList<Paper> &papers, const QHash<QString, KeptEntry> &kept, const NameStyle &style, bool all = false);

} // namespace Naming
