#include "naming.h"

#include <QDateTime>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cstring>
#include <iterator>

#include "bibtex.h"

namespace {

struct Field {
    QString name;
    QString letters;
    QString shorter;
    int most = 0;
};

struct Piece {
    QString text;
    std::optional<Field> field;
};

std::optional<Field> readField(const QString &body) {
    static const QStringList letters{"lower", "upper", "titlecase"};
    static const QStringList shorter{"compact", "surname", "initials"};
    static const QRegularExpression most("^max([1-9]\\d{0,3})$");
    const QStringList parts = body.split(':');
    if (!Naming::fields().contains(parts[0]))
        return {};
    Field field{parts[0], {}, {}, 0};
    for (const QString &part : parts.mid(1)) {
        if (letters.contains(part))
            field.letters = part;
        else if (shorter.contains(part))
            field.shorter = part;
        else if (const auto limit = most.match(part); limit.hasMatch())
            field.most = limit.captured(1).toInt();
        else
            return {};
    }
    return field;
}

QList<Piece> read(const QString &pattern) {
    QList<Piece> out;
    QString text;
    for (qsizetype at = 0; at < pattern.size(); ++at) {
        if (pattern[at] == '\\' && at + 1 < pattern.size() && QStringLiteral("[]\\").contains(pattern[at + 1])) {
            text += pattern[++at];
            continue;
        }
        const qsizetype end = pattern[at] == '[' ? pattern.indexOf(']', at) : -1;
        const auto field = end < 0 ? std::nullopt : readField(pattern.mid(at + 1, end - at - 1));
        if (!field) {
            text += pattern[at];
            continue;
        }
        if (!text.isEmpty())
            out.append({std::exchange(text, {}), {}});
        out.append({{}, field});
        at = end;
    }
    if (!text.isEmpty())
        out.append({text, {}});
    return out;
}

bool separates(QChar c) { return c == '-' || c == '_' || c == ' '; }

QString clip(const QString &text, qsizetype most) {
    if (most <= 0 || text.size() <= most)
        return text;
    qsizetype end = most;
    while (end > 0 && !separates(text[end]))
        --end;
    if (end == 0)
        end = text[most - 1].isHighSurrogate() ? most - 1 : most;
    while (end > 0 && separates(text[end - 1]))
        --end;
    return text.left(end);
}

QString clipBytes(QString text, qsizetype most) {
    while (text.toUtf8().size() > most)
        text = clip(text, text.size() - 1);
    return text;
}

QString folded(const QString &text) {
    QString out;
    for (const QChar c : text.normalized(QString::NormalizationForm_D))
        if (c.category() != QChar::Mark_NonSpacing)
            out += c;
    return out.normalized(QString::NormalizationForm_C);
}

QString withoutArticles(QString text) {
    static const QSet<QString> articles{"the", "a",   "an",  "el",  "la",  "los", "las", "un", "una", "unos", "unas",
                                        "le",  "les", "der", "die", "das", "il",  "lo",  "o",  "os",  "as"};
    while (true) {
        const qsizetype end = std::ranges::find_if(std::as_const(text), separates) - text.cbegin();
        if (end == text.size() || !articles.contains(text.left(end).toLower()))
            return text;
        text.remove(0, end + 1);
    }
}

QString tidy(const QString &raw, const NameStyle &style) {
    QString text = style.noAccents ? folded(raw) : raw.normalized(QString::NormalizationForm_C);
    if (style.letters == "lower")
        text = text.toLower();
    else if (style.letters == "upper")
        text = text.toUpper();
    QString out;
    char32_t gap = 0;
    for (const char32_t c : text.toUcs4()) {
        const bool word = QChar::isLetterOrNumber(c) || QChar::isMark(c);
        if (style.noSymbols && (c == '\'' || c == 0x2019))
            continue;
        if (c == '-' || c == '_' || QChar::isSpace(c) || !QChar::isPrint(c) || (c < 128 && strchr("/:*?\"<>|\\", int(c))) ||
            (style.ascii && c > 127) || (style.noSymbols && !word)) {
            gap = gap ? gap : c;
            continue;
        }
        if (gap && !out.isEmpty())
            out += style.separator == "space"                                                     ? ' '
                   : style.separator == "underscore" || (style.separator == "keep" && gap == '_') ? '_'
                                                                                                  : '-';
        gap = 0;
        out += QChar::fromUcs4(c);
    }
    return out;
}

QString titleCase(QString text) {
    bool first = true;
    for (QChar &c : text) {
        c = first ? c.toUpper() : c.toLower();
        first = !c.isLetterOrNumber() && c != '\'';
    }
    return text;
}

struct Folder {
    QString date;
    QString name;
};

Folder folderOf(const Paper &paper) {
    Folder out;
    for (QString folder = paper.folder(); !folder.isEmpty(); folder = folder.section('/', 0, -2)) {
        QString date;
        const QString name = Naming::withoutDate(folder.section('/', -1), &date);
        if (out.date.isEmpty())
            out.date = date;
        if (out.name.isEmpty())
            out.name = name;
        if (folder == paper.root || (!out.date.isEmpty() && !out.name.isEmpty()) || !folder.startsWith(paper.root + '/'))
            break;
    }
    return out;
}

QString shortened(const Field &field, const QString &value) {
    if (field.shorter == "compact")
        return QString(value).remove('-');
    if (field.shorter == "surname")
        return Bibtex::familyFirst(Bibtex::people(value).value(0)).section(',', 0, 0);
    if (field.shorter == "initials") {
        QString out;
        for (const QString &word : value.split(' ', Qt::SkipEmptyParts))
            if (word[0].isLetterOrNumber())
                out += word[0].toUpper();
        return out;
    }
    return value;
}

QString joined(QList<Piece> pieces) {
    for (qsizetype i = 0; i < pieces.size();) {
        if (!pieces[i].field || !pieces[i].text.isEmpty()) {
            ++i;
            continue;
        }
        if (i + 1 < pieces.size() && !pieces[i + 1].field)
            pieces.removeAt(i + 1);
        else if (i > 0 && !pieces[i - 1].field)
            pieces.removeAt(--i);
        pieces.removeAt(i);
    }
    QString out;
    for (const Piece &piece : std::as_const(pieces))
        out += piece.text;
    return out;
}

QString monthOf(qint64 modified) { return QDateTime::fromMSecsSinceEpoch(modified / 1000000).toString("yyyy-MM"); }

constexpr int longestStem = 240;

} // namespace

NameStyle NameStyle::from(const Settings &settings) {
    return {
        settings.value("namePattern").toString(),    settings.value("nameLetters").toString(), settings.value("nameSeparator").toString(),
        settings.value("nameNoSymbols").toBool(),    settings.value("nameNoAccents").toBool(), settings.value("nameAscii").toBool(),
        settings.value("nameNoArticles").toBool(),   settings.value("nameLongest").toInt(),    settings.value("nameFolderDate").toBool(),
        settings.value("nameMetadataDate").toBool(), settings.value("nameFileDate").toBool()};
}

namespace Naming {

QStringList fields() { return {"title", "author", "year", "date", "journal", "publisher", "name", "stem", "folder", "counter"}; }

QStringList unknown(const QString &pattern) {
    static const QRegularExpression bracket("(?<!\\\\)\\[[^\\]]*\\]");
    QStringList out;
    for (const Piece &piece : read(pattern)) {
        if (piece.field)
            continue;
        auto found = bracket.globalMatch(piece.text);
        while (found.hasNext())
            if (const QString text = found.next().captured(0); pattern.contains(text))
                out.append(text);
    }
    return out;
}

QString withoutDate(const QString &stem, QString *date) {
    static const struct {
        QRegularExpression shape;
        int year;
        int month;
    } shapes[] = {
        {QRegularExpression("(?<!\\d)((?:19|20)\\d{2})[-_./ ](0[1-9]|1[0-2])[-_./ ](?:0[1-9]|[12]\\d|3[01])(?!\\d)"), 1, 2},
        {QRegularExpression("(?<!\\d)(?:0[1-9]|[12]\\d|3[01])[-_./ ](0[1-9]|1[0-2])[-_./ ]((?:19|20)\\d{2})(?!\\d)"), 2, 1},
        {QRegularExpression("(?<!\\d)((?:19|20)\\d{2})[-_.](0[1-9]|1[0-2])(?!\\d)"), 1, 2},
        {QRegularExpression("(?<!\\d)((?:19|20)\\d{2})(?!\\d)"), 1, 0},
    };
    QString out = stem;
    for (const auto &[shape, year, month] : shapes) {
        const auto match = shape.match(stem);
        if (!match.hasMatch())
            continue;
        if (date)
            *date = match.captured(year) + (month ? '-' + match.captured(month) : QString());
        out.replace(match.capturedStart(), match.capturedLength(), " ");
        break;
    }
    while (!out.isEmpty() && separates(out.front()))
        out.remove(0, 1);
    while (!out.isEmpty() && separates(out.back()))
        out.chop(1);
    return out;
}

bool saysNothing(const QString &stem) {
    static const QSet<QString> generic{"document",   "documento", "doc",      "docs",      "file",    "archivo",  "scan",       "scanned",
                                       "escaneo",    "escaneado", "untitled", "sintitulo", "pdf",     "download", "downloaded", "descarga",
                                       "descargado", "image",     "img",      "new",       "nuevo",   "copy",     "copia",      "paper",
                                       "main",       "article",   "articulo", "artículo",  "fulltext"};
    QString letters;
    for (const QChar c : stem)
        if (c.isLetter())
            letters += c.toLower();
    return letters.isEmpty() || generic.contains(letters);
}

QString safe(const QString &name) {
    QString stem = name.endsWith(".pdf", Qt::CaseInsensitive) ? name.chopped(4) : name;
    for (QChar &c : stem)
        if (c == '/' || c == ':' || !c.isPrint())
            c = c.isSurrogate() ? c : QChar('-');
    const auto loose = [](QChar c) { return separates(c) || c == '.' || c.isSpace(); };
    while (!stem.isEmpty() && loose(stem.front()))
        stem.remove(0, 1);
    while (!stem.isEmpty() && loose(stem.back()))
        stem.chop(1);
    stem = clipBytes(stem, longestStem);
    return stem.isEmpty() ? QString() : stem + ".pdf";
}

NewName propose(const Paper &paper, const QString &bibtex, const NameStyle &style, int copy) {
    NewName out;
    out.path = paper.path;
    const BibEntry entry = bibtex.isEmpty() ? BibEntry() : Bibtex::parse(bibtex).value_or(BibEntry());
    const auto cited = [&](const QString &one, const QString &other = {}) {
        const QString value = entry.value(one);
        return Bibtex::plain(value.isEmpty() && !other.isEmpty() ? entry.value(other) : value);
    };
    const auto known = [&](const QString &own, const QString &cited) {
        return (paper.edited && !own.isEmpty()) || cited.isEmpty() ? own : cited;
    };
    const QString stem = paper.fileName().endsWith(".pdf", Qt::CaseInsensitive) ? paper.fileName().chopped(4) : paper.fileName();
    QString date;
    QString name = withoutDate(stem, &date);
    const Folder folder = folderOf(paper);
    if (Naming::saysNothing(name) && !folder.name.isEmpty())
        name = name.isEmpty() ? folder.name : folder.name + '-' + name;

    const QString year = known(paper.edited && paper.year ? QString::number(paper.year) : QString(), cited("year", "date").left(4));
    if (!year.isEmpty()) {
        date = date.startsWith(year) ? date : year;
    } else if (date.isEmpty() && style.folderDate) {
        date = folder.date;
    }
    if (date.isEmpty() && ((style.metadataDate && paper.year) || style.fileDate)) {
        date = style.metadataDate && paper.year ? QString::number(paper.year) : monthOf(paper.modified);
        out.guessedYear = true;
    }

    QList<Piece> pieces = read(style.pattern);
    bool dated = false;
    bool counted = false;
    bool anything = false;
    for (Piece &piece : pieces) {
        if (!piece.field)
            continue;
        const Field &field = *piece.field;
        QString value;
        if (field.name == "title")
            value = known(paper.title, cited("title"));
        else if (field.name == "author")
            value = known(paper.author, cited("author", "editor"));
        else if (field.name == "journal")
            value = cited("journal", "journaltitle");
        else if (field.name == "publisher")
            value = cited("publisher");
        else if (field.name == "folder")
            value = folder.name;
        else if (field.name == "stem")
            value = stem;
        else if (field.name == "counter")
            value = copy > 1 ? QString::number(copy) : QString();
        else if (field.name == "date" || field.name == "year")
            value = field.name == "year" ? date.left(4) : date;
        if (field.name == "name" || (field.name == "title" && value.isEmpty()))
            value = name;
        dated = dated || field.name == "date" || field.name == "year";
        counted = counted || field.name == "counter";
        value = tidy(shortened(field, value), style);
        if (style.noArticles && (field.name == "title" || field.name == "name"))
            value = withoutArticles(value);
        value = field.letters == "lower"       ? value.toLower()
                : field.letters == "upper"     ? value.toUpper()
                : field.letters == "titlecase" ? titleCase(value)
                                               : value;
        piece.text = clip(value, field.most);
        anything = anything || (field.name != "counter" && !piece.text.isEmpty());
        if (piece.text.isEmpty() && field.name != "counter" && !out.missing.contains(field.name))
            out.missing.append(field.name);
    }
    out.guessedYear = out.guessedYear && dated;
    if (!anything)
        return out;
    QString made = clip(joined(pieces), style.longest);
    if (copy > 1 && !counted) {
        const QString tail = (style.separator == "underscore" ? '_' : '-') + QString::number(copy);
        made = clip(clipBytes(made, longestStem - tail.size()), style.longest > tail.size() ? style.longest - tail.size() : 0) + tail;
    }
    out.to = safe(made);
    return out;
}

QList<NewName> plan(const QList<Paper> &papers, const QHash<QString, KeptEntry> &kept, const NameStyle &style, bool all) {
    QList<NewName> out;
    QSet<QString> promised;
    for (const Paper &paper : papers) {
        if (!paper.root.isEmpty() && !paper.path.startsWith(paper.root + '/'))
            continue;
        const QString bibtex = kept.value(paper.path).text;
        const QString folder = paper.folder() + '/';
        QString before;
        for (int copy = 1;; ++copy) {
            NewName name = propose(paper, bibtex, style, copy);
            if (name.to.isEmpty() || name.to == before || folder + name.to == paper.path) {
                name.to = paper.path;
                if (all)
                    out.append(name);
                break;
            }
            before = name.to;
            name.to = folder + name.to;
            if (promised.contains(name.to.toCaseFolded()) || !Files::free(paper.path, name.to))
                continue;
            promised.insert(name.to.toCaseFolded());
            out.append(name);
            break;
        }
    }
    return out;
}

} // namespace Naming
