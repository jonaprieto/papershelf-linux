#include "bibtex.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace {

const QStringList fieldOrder{"title",     "author", "editor", "year",       "date",        "month",     "journal",     "journaltitle",
                             "booktitle", "series", "volume", "number",     "pages",       "publisher", "institution", "school",
                             "isbn",      "doi",    "eprint", "eprinttype", "eprintclass", "url",       "file"};

const QHash<QString, QString> keywords{{"report", "techreport"}, {"thesis", "phdthesis"}};
const QHash<QString, QString> aliases{{"techreport", "report"},        {"phdthesis", "thesis"},  {"mastersthesis", "thesis"},
                                      {"conference", "inproceedings"}, {"electronic", "online"}, {"www", "online"}};

QStringList wrap(const QString &value, qsizetype width) {
    if (width < 20 || value.size() <= width)
        return {value};
    QStringList lines;
    QString line;
    for (const QString &word : value.split(' ')) {
        if (!line.isEmpty() && line.size() + 1 + word.size() > width) {
            lines.append(line);
            line = word;
        } else {
            line += (line.isEmpty() ? "" : " ") + word;
        }
    }
    lines.append(line);
    return lines;
}

} // namespace

QString BibEntry::value(const QString &name) const {
    for (const BibField &field : fields)
        if (field.name == name)
            return field.value;
    return {};
}

void BibEntry::set(const QString &name, const QString &value) {
    if (value.trimmed().isEmpty())
        return;
    for (BibField &field : fields) {
        if (field.name == name) {
            field = {name, value.simplified(), false};
            return;
        }
    }
    fields.append({name, value.simplified(), false});
}

BibStyle BibStyle::from(const Settings &settings) {
    BibStyle style;
    style.type = settings.value("bibType").toString();
    style.standard = settings.value("bibStandard").toString();
    style.lineWidth = settings.value("bibLineWidth").toInt();
    style.indent = settings.value("bibIndent").toInt();
    style.align = settings.value("bibAlign").toBool();
    style.quotes = settings.value("bibDelimiter").toString() == "quotes";
    style.trailingComma = settings.value("bibTrailingComma").toBool();
    style.blankLines = settings.value("bibBlankLines").toBool();
    style.sortFields = settings.value("bibSortFields").toBool();
    style.lowerCapitals = settings.value("bibDropAllCaps").toBool();
    style.withFile = !settings.value("bibOmitFile").toBool();
    style.byFolder = settings.value("bibOrder").toString() == "folder";
    style.completeOnly = settings.value("bibCompleteOnly").toBool();
    return style;
}

namespace Bibtex {

QString letters(const QString &text) {
    QString out;
    for (const QChar c : text.normalized(QString::NormalizationForm_D))
        if (c.isLetterOrNumber())
            out.append(c.toLower());
    return out;
}

QStringList types() { return {"article", "inproceedings", "book", "incollection", "inbook", "report", "thesis", "online", "misc"}; }

QString escape(const QString &plain) {
    QString out;
    for (const QChar c : plain) {
        if (c == '\\')
            out += "\\textbackslash{}";
        else if (c == '~')
            out += "\\textasciitilde{}";
        else if (c == '^')
            out += "\\textasciicircum{}";
        else if (QStringLiteral("{}$&%#_").contains(c))
            out += QChar('\\') + QString(c);
        else
            out += c;
    }
    return out;
}

QString plain(const QString &latex) {
    static const QHash<QString, ushort> accents{{"`", 0x300}, {"'", 0x301}, {"^", 0x302},  {"~", 0x303}, {"=", 0x304},
                                                {"u", 0x306}, {".", 0x307}, {"\"", 0x308}, {"r", 0x30a}, {"H", 0x30b},
                                                {"v", 0x30c}, {"c", 0x327}, {"k", 0x328}};
    static const QList<QPair<QString, QString>> words{{"textbackslash", ""},
                                                      {"textasciitilde", "~"},
                                                      {"textasciicircum", "^"},
                                                      {"ss", "ß"},
                                                      {"ae", "æ"},
                                                      {"AE", "Æ"},
                                                      {"oe", "œ"},
                                                      {"OE", "Œ"},
                                                      {"aa", "å"},
                                                      {"AA", "Å"},
                                                      {"o", "ø"},
                                                      {"O", "Ø"},
                                                      {"l", "ł"},
                                                      {"L", "Ł"},
                                                      {"i", "ı"}};
    static const QRegularExpression accent(
        "\\\\(?:([`'^\"~=.])\\s*|([uvHckr])(?=[\\s{])\\s*)(?:\\{\\s*\\\\?(\\p{L})\\s*\\}|\\\\?(\\p{L}))");
    static const QRegularExpression command("\\\\([A-Za-z]+)\\s*(?:\\{\\})?");
    QString out;
    qsizetype at = 0;
    for (auto found = accent.globalMatch(latex); found.hasNext();) {
        const auto match = found.next();
        out += latex.mid(at, match.capturedStart() - at) + match.captured(3) + match.captured(4) +
               QChar(accents.value(match.captured(1) + match.captured(2)));
        at = match.capturedEnd();
    }
    const QString rest = out + latex.mid(at);
    out.clear();
    at = 0;
    for (auto found = command.globalMatch(rest); found.hasNext();) {
        const auto match = found.next();
        const auto word = std::ranges::find(words, match.captured(1), &QPair<QString, QString>::first);
        out += rest.mid(at, match.capturedStart() - at) + (word == words.end() ? QString() : word->second);
        at = match.capturedEnd();
    }
    out += rest.mid(at);
    static const QRegularExpression escaped("\\\\([&%$#_{}])|[{}]");
    return out.replace(escaped, "\\1").replace("--", "-").simplified().normalized(QString::NormalizationForm_C);
}

QStringList people(const QString &authors) {
    static const QRegularExpression strong("\\s*;\\s*|\\s+&\\s+|,?\\s+and\\s+");
    QStringList names = authors.simplified().split(strong, Qt::SkipEmptyParts);
    if (names.size() != 1 && !authors.contains(';'))
        if (const QStringList first = names.value(0).split(", ", Qt::SkipEmptyParts);
            first.size() > 1 && std::all_of(first.begin(), first.end(), [](const QString &name) { return name.contains(' '); }))
            names = first + names.mid(1);
    if (names.size() == 1) {
        const QStringList parts = names[0].split(',', Qt::SkipEmptyParts);
        const bool inverted = parts.size() == 2 && (!parts[0].trimmed().contains(' ') || !parts[1].trimmed().contains(' '));
        if (!inverted)
            names = parts;
    }
    for (QString &name : names)
        name = name.trimmed();
    names.removeAll(QString());
    return names;
}

QString familyFirst(const QString &name) {
    const QString clean = name.simplified();
    if (clean.contains(','))
        return clean;
    const QStringList words = clean.split(' ');
    qsizetype family = words.size() - 1;
    for (qsizetype i = 1; i < words.size() - 1; ++i) {
        if (words[i][0].isLower()) {
            family = i;
            break;
        }
    }
    return family < 1 ? clean : words.mid(family).join(' ') + ", " + words.first(family).join(' ');
}

QString citationKey(const QString &author, const QString &year, const QString &title) {
    const QString family = familyFirst(author).section(',', 0, 0).trimmed().section(' ', -1);
    QStringList parts{letters(family), letters(year)};
    for (const QString &word : title.split(' ', Qt::SkipEmptyParts)) {
        if (const QString first = letters(word); !first.isEmpty()) {
            parts.append(first);
            break;
        }
    }
    parts.removeAll(QString());
    return parts.isEmpty() ? QStringLiteral("entry") : parts.join(':');
}

BibEntry draft(const Paper &paper, const BibStyle &style) {
    BibEntry entry;
    entry.type = style.type;
    const QStringList names = people(paper.author);
    const QString year = paper.year ? QString::number(paper.year) : QString();
    entry.key = citationKey(names.value(0), year, paper.shownTitle());
    entry.set("title", escape(paper.shownTitle()));
    QStringList authors;
    for (const QString &name : names)
        authors.append(escape(familyFirst(name)));
    entry.set("author", authors.join(" and "));
    entry.set("year", year);
    if (style.withFile)
        entry.set("file", paper.path);
    return entry;
}

namespace {

std::optional<QString> readValue(const QString &text, qsizetype &at, QChar open, QChar close) {
    const bool bare = open != '{' && open != '"';
    const qsizetype from = bare ? at : ++at;
    const auto ends = [&](QChar c) { return bare ? c == ',' || c == close : c == (open == '{' ? '}' : '"'); };
    int depth = 0;
    for (; at < text.size(); ++at) {
        const QChar c = text[at];
        if (c == '\\' && at + 1 < text.size()) {
            ++at;
            continue;
        }
        if (depth == 0 && ends(c))
            break;
        depth += c == '{' ? 1 : c == '}' ? -1 : 0;
        if (depth < 0)
            return {};
    }
    if (at >= text.size())
        return {};
    QString value = text.mid(from, at - from).simplified();
    if (!bare)
        ++at;
    else if (value.isEmpty())
        return {};
    return value;
}

} // namespace

std::optional<BibEntry> parse(const QString &text) {
    static const QRegularExpression head("^\\s*(?:%[^\\n]*\\n\\s*)*@\\s*(\\w+)\\s*([{(])\\s*([^\\s,{}()=\"]+)\\s*(?=[,})])");
    static const QRegularExpression name("\\G[\\s,]*([\\w-]+)\\s*=\\s*");
    const auto start = head.match(text);
    if (!start.hasMatch())
        return {};
    const QChar close = start.captured(2) == "{" ? '}' : ')';
    BibEntry entry;
    entry.type = start.captured(1).toLower();
    entry.type = aliases.value(entry.type, entry.type);
    entry.key = start.captured(3);
    qsizetype at = start.capturedEnd();
    while (true) {
        while (at < text.size() && (text[at].isSpace() || text[at] == ','))
            ++at;
        if (at >= text.size())
            return {};
        if (text[at] == close)
            return text.mid(at + 1).trimmed().isEmpty() ? std::optional(entry) : std::nullopt;
        const auto field = name.match(text, at);
        if (!field.hasMatch())
            return {};
        at = field.capturedEnd();
        const QChar open = at < text.size() ? text[at] : QChar();
        const std::optional<QString> value = readValue(text, at, open, close);
        if (!value)
            return {};
        entry.fields.append({field.captured(1).toLower(), *value, open != '{' && open != '"'});
    }
}

QStringList missing(const BibEntry &entry, const QString &standard) {
    const bool classic = standard == "classic";
    static const QStringList known = types();
    QStringList needed;
    if (entry.type == "article")
        needed = {"author", "title", "journal", "year"};
    else if (entry.type == "book")
        needed = classic ? QStringList{"author|editor", "title", "publisher", "year"} : QStringList{"author", "title", "year"};
    else if (entry.type == "inbook")
        needed = classic ? QStringList{"author|editor", "title", "publisher", "year"} : QStringList{"author", "title", "booktitle", "year"};
    else if (entry.type == "inproceedings")
        needed = {"author", "title", "booktitle", "year"};
    else if (entry.type == "incollection")
        needed = classic ? QStringList{"author", "title", "booktitle", "publisher", "year"}
                         : QStringList{"author", "title", "editor", "booktitle", "year"};
    else if (entry.type == "report")
        needed = {"author", "title", "institution", "year"};
    else if (entry.type == "thesis")
        needed = {"author", "title", classic ? "school" : "institution|school", "year"};
    else if (entry.type == "online")
        needed = classic ? QStringList{"title"} : QStringList{"author|editor", "title", "doi|eprint|url", "year"};
    else if (!classic && known.contains(entry.type))
        needed = {"title"};
    static const QHash<QString, QStringList> also{{"journal", {"journaltitle"}}, {"year", {"date"}}};
    needed.removeIf([&](const QString &group) {
        QStringList names = group.split('|');
        for (const QString &name : group.split('|'))
            names += also.value(name);
        return std::any_of(names.begin(), names.end(), [&](const QString &name) { return !entry.value(name).isEmpty(); });
    });
    for (QString &group : needed)
        group.replace('|', " or ");
    return needed;
}

QString write(BibEntry entry, const BibStyle &style) {
    std::stable_sort(entry.fields.begin(), entry.fields.end(), [&](const BibField &a, const BibField &b) {
        if (style.sortFields)
            return a.name < b.name;
        auto place = [](const BibField &field) { return size_t(fieldOrder.indexOf(field.name)); };
        return place(a) < place(b);
    });
    qsizetype widest = 0;
    for (const BibField &field : std::as_const(entry.fields))
        widest = std::max(widest, field.name.size());
    QStringList lines{'@' + keywords.value(entry.type, entry.type) + '{' + entry.key + ','};
    for (qsizetype i = 0; i < entry.fields.size(); ++i) {
        BibField field = entry.fields[i];
        const QString comma = style.trailingComma || i + 1 < entry.fields.size() ? "," : "";
        QString lead = QString(style.indent, ' ') + field.name;
        if (style.align)
            lead += QString(widest - field.name.size(), ' ');
        lead += " = ";
        if (field.bare) {
            lines.append(lead + field.value + comma);
            continue;
        }
        static const QRegularExpression range("(\\d)\\s*[-\\x{2010}-\\x{2015}]+\\s*(\\d)");
        if (field.name == "pages")
            field.value.replace(range, "\\1--\\2");
        if (style.lowerCapitals && field.name != "doi" && field.name != "isbn" && field.name != "file" && field.name != "url" &&
            field.value == field.value.toUpper() && field.value != field.value.toLower())
            field.value = field.value.toLower();
        const bool quotes = style.quotes && !field.value.contains('"');
        lead += quotes ? '"' : '{';
        lines.append(lead +
                     wrap(field.value, style.lineWidth > 0 ? style.lineWidth - lead.size() - 2 : field.value.size())
                         .join('\n' + QString(lead.size(), ' ')) +
                     (quotes ? '"' : '}') + comma);
    }
    return lines.join('\n') + "\n}";
}

QString extract(const QString &reply) {
    const qsizetype from = reply.indexOf('@');
    int depth = 0;
    for (qsizetype at = std::max<qsizetype>(from, 0); from >= 0 && at < reply.size(); ++at) {
        if (reply[at] == '{')
            ++depth;
        else if (reply[at] == '}' && --depth == 0)
            return reply.mid(from, at - from + 1);
    }
    return {};
}

QList<Citation> bibliography(const QList<Paper> &papers, const QHash<QString, KeptEntry> &kept, const BibStyle &style) {
    QList<Citation> out;
    QSet<QString> taken;
    for (const Paper &paper : papers) {
        const KeptEntry own = kept.value(paper.path);
        Citation citation{paper.path, paper.shownTitle(), {}, own.text, {}, true, !own.text.isEmpty()};
        if (citation.kept) {
            const auto entry = parse(own.text);
            citation.parsed = entry.has_value();
            if (entry) {
                citation.key = entry->key;
                citation.missing = missing(*entry, style.standard);
                taken.insert(entry->key);
            }
        }
        out.append(citation);
    }
    QHash<QString, int> suffixes;
    for (qsizetype i = 0; i < out.size(); ++i) {
        if (out[i].kept)
            continue;
        BibEntry entry = draft(papers[i], style);
        const QString stem = entry.key;
        for (int &n = suffixes[stem]; taken.contains(entry.key); ++n)
            entry.key = n < 26 ? stem + QChar('a' + n) : stem + QString::number(n);
        taken.insert(entry.key);
        out[i].key = entry.key;
        out[i].missing = missing(entry, style.standard);
        out[i].text = write(entry, style);
    }
    if (style.completeOnly)
        out.removeIf([](const Citation &citation) { return !citation.parsed || !citation.missing.isEmpty(); });
    std::stable_sort(out.begin(), out.end(), [&](const Citation &a, const Citation &b) {
        const QString first = style.byFolder ? a.path.section('/', 0, -2) : QString();
        const QString second = style.byFolder ? b.path.section('/', 0, -2) : QString();
        return first == second ? a.key < b.key : first < second;
    });
    return out;
}

QString document(const QList<Citation> &citations, const BibStyle &style) {
    QStringList blocks;
    for (const Citation &citation : citations) {
        QString comment;
        if (!citation.parsed)
            comment = "% The entry for \"" + citation.title + "\" does not read as BibTeX\n";
        else if (!citation.missing.isEmpty())
            comment = "% " + citation.key + " is missing " + citation.missing.join(", ") + " required by " +
                      (style.standard == "classic" ? "BibTeX" : "biblatex") + "\n";
        blocks.append(comment + citation.text);
    }
    return blocks.isEmpty() ? QString() : blocks.join(style.blankLines ? "\n\n" : "\n") + "\n";
}

} // namespace Bibtex

void BibtexColours::setColours(const QColor &type, const QColor &key, const QColor &field, const QColor &comment) {
    m_type.setForeground(type);
    m_key.setForeground(key);
    m_field.setForeground(field);
    m_comment.setForeground(comment);
    rehighlight();
}

void BibtexColours::highlightBlock(const QString &text) {
    static const QRegularExpression head("^\\s*(@\\w+)\\s*[{(]\\s*([^,\\s]*)");
    static const QRegularExpression field("^\\s*([\\w-]+)\\s*=");
    if (text.trimmed().startsWith('%')) {
        setFormat(0, int(text.size()), m_comment);
    } else if (const auto match = head.match(text); match.hasMatch()) {
        setFormat(int(match.capturedStart(1)), int(match.capturedLength(1)), m_type);
        setFormat(int(match.capturedStart(2)), int(match.capturedLength(2)), m_key);
    } else if (const auto match = field.match(text); match.hasMatch()) {
        setFormat(int(match.capturedStart(1)), int(match.capturedLength(1)), m_field);
    }
}
