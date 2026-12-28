#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QSyntaxHighlighter>

#include <optional>

#include "library.h"
#include "settings.h"

struct BibField {
    QString name;
    QString value;
    bool bare = false;
    bool operator==(const BibField &) const = default;
};

struct BibEntry {
    QString type;
    QString key;
    QList<BibField> fields;

    QString value(const QString &name) const;
    void set(const QString &name, const QString &value);
    bool operator==(const BibEntry &) const = default;
};

struct BibStyle {
    QString type = "article";
    QString standard = "biblatex";
    int lineWidth = 80;
    int indent = 2;
    bool align = true;
    bool quotes = false;
    bool trailingComma = true;
    bool blankLines = true;
    bool sortFields = false;
    bool lowerCapitals = false;
    bool withFile = false;
    bool byFolder = false;
    bool completeOnly = false;

    static BibStyle from(const Settings &settings);
};

struct Citation {
    QString path;
    QString title;
    QString key;
    QString text;
    QStringList missing;
    bool parsed = true;
    bool kept = false;
};

namespace Bibtex {

QStringList types();
QString escape(const QString &plain);
QString plain(const QString &latex);
QStringList people(const QString &authors);
QString familyFirst(const QString &name);
QString citationKey(const QString &author, const QString &year, const QString &title);
QString letters(const QString &text);

BibEntry draft(const Paper &paper, const BibStyle &style);
std::optional<BibEntry> parse(const QString &text);
QStringList missing(const BibEntry &entry, const QString &standard);
QString write(BibEntry entry, const BibStyle &style);
QString extract(const QString &reply);

QList<Citation> bibliography(const QList<Paper> &papers, const QHash<QString, KeptEntry> &kept, const BibStyle &style);
QString document(const QList<Citation> &citations, const BibStyle &style);

} // namespace Bibtex

class BibtexColours : public QSyntaxHighlighter {
    Q_OBJECT

public:
    using QSyntaxHighlighter::QSyntaxHighlighter;
    void setColours(const QColor &type, const QColor &key, const QColor &field, const QColor &comment);

protected:
    void highlightBlock(const QString &text) override;

private:
    QTextCharFormat m_type;
    QTextCharFormat m_key;
    QTextCharFormat m_field;
    QTextCharFormat m_comment;
};
