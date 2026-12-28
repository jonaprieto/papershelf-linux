#include <QCryptographicHash>
#include <QEventLoop>
#include <QFileInfo>
#include <QTimer>

#include "mcptool.h"
#include "notes.h"

using namespace Mcp;

namespace {

QJsonObject whichColour() {
    return {{"style_id", typed("string", "A highlighter from get_highlight_profile.")},
            {"color", typed("string", "Six-digit hex such as #FFCC00. Wins over style_id.")}};
}

QJsonObject markRow(const QVariantMap &mark) {
    QJsonObject row{{"id", mark["id"].toString()},
                    {"short_id", mark["shortId"].toString()},
                    {"page", mark["page"].toInt() + 1},
                    {"kind", mark["type"].toString().toLower()},
                    {"color", mark["colour"].value<QColor>().name().toUpper()},
                    {"meaning", mark["meaning"].toString().isEmpty() ? QStringLiteral("Note") : mark["meaning"].toString()}};
    if (const QString label = mark["label"].toString(); label != QString::number(mark["page"].toInt() + 1))
        row["page_label"] = label;
    for (const auto &[from, to] : {std::pair{"styleId", "style_id"}, {"quoted", "quoted"}, {"note", "note"}, {"author", "author"}})
        if (const QString value = mark[QLatin1String(from)].toString(); !value.isEmpty())
            row[QLatin1String(to)] = value;
    if (const QDateTime modified = mark["modified"].toDateTime(); modified.isValid())
        row["modified_at"] = modified.toUTC().toString(Qt::ISODate);
    QJsonArray replies;
    for (const QVariant &reply : mark["replies"].toList())
        replies.append(QJsonObject::fromVariantMap(reply.toMap()));
    if (!replies.isEmpty())
        row["replies"] = replies;
    return row;
}

QString markLine(const QJsonObject &mark) {
    QString line = QStringLiteral("p. %1 #%2 [%3] \"%4\"")
                       .arg(mark["page"].toInt())
                       .arg(mark["short_id"].toString(), mark["meaning"].toString(), mark["quoted"].toString());
    if (mark.contains("note"))
        line += "\n    note: " + mark["note"].toString();
    for (const QJsonValue reply : mark["replies"].toArray())
        line += QStringLiteral("\n    %1: %2").arg(reply["author"].toString(), reply["text"].toString());
    return line;
}

const QVariantMap findMark(const Document &document, const QString &wanted) {
    const QString id = wanted.startsWith('#') ? wanted.mid(1) : wanted;
    for (const QVariant &mark : document.marks())
        if (mark.toMap()["id"].toString() == id || mark.toMap()["shortId"].toString() == id)
            return mark.toMap();
    throw ToolError{QStringLiteral("there is no mark '%1' in that document; call list_highlights for the ids it has now").arg(wanted)};
}

QColor colourFrom(const QString &text) {
    static const QRegularExpression hex("^#?([0-9A-Fa-f]{6})$");
    const auto match = hex.match(text);
    if (!match.hasMatch())
        throw ToolError{"'color' must be six hex digits, like #FFCC00"};
    return QColor('#' + match.captured(1));
}

QColor wantedColour(Context &context, const Target &target) {
    if (context.has("color"))
        return colourFrom(context.text("color"));
    if (!context.has("style_id"))
        return {};
    for (const HighlightStyle &style : context.highlighters.resolved(Highlighters::scopesFor(target.path, target.id)))
        if (style.id == context.text("style_id"))
            return style.colour;
    throw ToolError{"there is no highlighter with that style_id; call get_highlight_profile first"};
}

QString signature(const Context &context) {
    const QString chosen = context.text("author");
    return !chosen.isEmpty() ? chosen : context.client.isEmpty() ? QStringLiteral("Assistant") : context.client;
}

QString writeNotes(const Document &document) {
    QString error;
    return Notes::writeSidecar(document.path(), document.notesMarkdown(), !document.marks().isEmpty(), &error) ? QString() : error;
}

std::unique_ptr<Document> change(Context &context, const Target &target, QList<MarkEdit> &edits, QString *trouble) {
    QString error;
    if (!PdfFile::edit(target.path, edits, &error))
        throw ToolError{QStringLiteral("the PDF was not changed: %1").arg(error)};
    auto document = open(context, target);
    if (context.settings.value("syncNotesSidecar").toBool())
        if (const QString problem = writeNotes(*document); !problem.isEmpty())
            *trouble = "\nThe notes file was not updated: " + problem;
    return document;
}

QString scopeOf(Context &context, QStringList *scopes, QString *label) {
    const QString implied = context.has("path") || context.has("document_id") ? "document" : context.has("folder") ? "folder" : "library";
    const QString scope = context.has("scope") ? context.text("scope") : implied;
    if (scope == "library") {
        *scopes = {""};
        *label = "the whole library";
        return {};
    }
    if (scope == "folder") {
        const QString folder = QFileInfo(context.need("folder")).canonicalFilePath();
        if (!QFileInfo(folder).isDir())
            throw ToolError{QStringLiteral("no such folder: %1").arg(context.text("folder"))};
        *scopes = Highlighters::scopesFor(folder + "/x", {});
        scopes->removeLast();
        *label = folder;
        return "folder:" + folder;
    }
    if (scope == "document") {
        const Target paper = target(context);
        *scopes = Highlighters::scopesFor(paper.path, paper.id);
        *label = paper.path;
        return scopes->last();
    }
    throw ToolError{"'scope' must be library, folder or document"};
}

QJsonObject styleRow(const HighlightStyle &style) {
    return {{"style_id", style.id}, {"color", style.colour.name().toUpper()}, {"meaning", style.meaning}};
}

void checkSaved(const Highlighters &highlighters) {
    if (!highlighters.error().isEmpty())
        throw ToolError{highlighters.error()};
}

Output listHighlights(Context &context) {
    const Target paper = target(context);
    const auto document = open(context, paper);
    QJsonArray rows;
    QStringList lines;
    for (const QVariant &mark : document->marks()) {
        rows.append(markRow(mark.toMap()));
        lines.append(markLine(rows.last().toObject()));
    }
    const QString revision = QString::fromLatin1(
        QCryptographicHash::hash(QJsonDocument(rows).toJson(QJsonDocument::Compact), QCryptographicHash::Sha1).toHex().left(16));
    QJsonObject data{{"path", paper.path}, {"document_id", paper.id}, {"revision", revision}, {"count", rows.size()}};
    if (context.text("since_revision") == revision) {
        data["changed"] = false;
        return {"Nothing has changed since that revision.", data};
    }
    data["changed"] = true;
    data["marks"] = rows;
    return {rows.isEmpty() ? QStringLiteral("Nothing is marked in %1.").arg(paper.path) : lines.join('\n'), data};
}

Output addHighlight(Context &context) {
    const Target paper = target(context);
    const QString passage = context.need("text");
    const QHash<QString, QString> kinds{{"highlight", "Highlight"}, {"underline", "Underline"}, {"strikeout", "StrikeOut"}};
    const QString kind = kinds.value(context.has("kind") ? context.text("kind") : QStringLiteral("highlight"));
    if (kind.isEmpty())
        throw ToolError{"'kind' must be highlight, underline or strikeout"};
    MarkEdit edit;
    edit.kind = MarkEdit::Add;
    {
        PdfFile file;
        if (!file.open(paper.path))
            throw ToolError{file.isLocked() ? QStringLiteral("that PDF needs a password, so it can't be marked") : file.error()};
        edit.mark.page = context.page(file.pageCount()) - 1;
        const PageText text = file.text(edit.mark.page);
        const auto places = text.locate(passage);
        if (places.isEmpty())
            throw ToolError{QStringLiteral("that passage is not on page %1; read_page gives the page's own words").arg(edit.mark.page + 1)};
        if (places.size() > 1)
            throw ToolError{QStringLiteral("that passage is on page %1 %2 times; quote more of it, so it names one place")
                                .arg(edit.mark.page + 1)
                                .arg(places.size())};
        edit.mark.rects = text.lineRects(places[0].first, places[0].second);
    }
    edit.mark.type = kind;
    edit.mark.colour = wantedColour(context, paper);
    if (!edit.mark.colour.isValid())
        edit.mark.colour = context.highlighters.resolved(Highlighters::scopesFor(paper.path, paper.id)).constFirst().colour;
    edit.mark.note = context.text("note");
    edit.mark.author = signature(context);
    edit.mark.modified = QDateTime::currentDateTime();
    QList<MarkEdit> edits{edit};
    QString trouble;
    const auto document = change(context, paper, edits, &trouble);
    const QJsonObject row = markRow(findMark(*document, edits[0].mark.id));
    return {"Added " + markLine(row) + trouble, {{"mark", row}}};
}

Mark markFrom(const QVariantMap &found, const Target &paper) {
    PdfFile file;
    if (file.open(paper.path))
        for (const Mark &mark : file.marks(false))
            if (mark.id == found["id"].toString())
                return mark;
    throw ToolError{"the mark is no longer in the file"};
}

Output updateHighlight(Context &context) {
    const Target paper = target(context);
    const QVariantMap found = findMark(*open(context, paper), context.need("id"));
    const QColor colour = wantedColour(context, paper);
    if (!colour.isValid() && !context.has("note") && !context.has("reply"))
        throw ToolError{"give 'note', 'reply', 'color' or 'style_id'"};
    MarkEdit edit{MarkEdit::Note, markFrom(found, paper)};
    edit.mark.modified = QDateTime::currentDateTime();
    QList<MarkEdit> edits;
    if (context.has("note")) {
        Thread thread = Notes::parse(edit.mark.note);
        thread.body = context.text("note");
        edit.mark.note = Notes::compose(thread);
    }
    if (const QString reply = context.text("reply"); !reply.isEmpty())
        edit.mark.note = Notes::withReply(edit.mark.note, signature(context), reply, edit.mark.modified);
    if (context.has("note") || context.has("reply"))
        edits.append(edit);
    if (colour.isValid()) {
        edit.kind = MarkEdit::Recolour;
        edit.mark.colour = colour;
        edits.append(edit);
    }
    QString trouble;
    const auto document = change(context, paper, edits, &trouble);
    const QJsonObject row = markRow(findMark(*document, found["id"].toString()));
    return {"Updated " + markLine(row) + trouble, {{"mark", row}}};
}

Output removeHighlight(Context &context) {
    const Target paper = target(context);
    const QVariantMap found = findMark(*open(context, paper), context.need("id"));
    if (!found["removable"].toBool())
        throw ToolError{"PaperShelf only removes marks on text, not drawings or text boxes"};
    QList<MarkEdit> edits{MarkEdit{MarkEdit::Remove, markFrom(found, paper)}};
    QString trouble;
    change(context, paper, edits, &trouble);
    const QJsonObject row = markRow(found);
    return {"Removed " + markLine(row) + trouble, {{"mark", row}}};
}

Output exportNotes(Context &context) {
    const Target paper = target(context);
    const auto document = open(context, paper);
    if (document->marks().isEmpty())
        throw ToolError{"nothing is marked in that document, so it has no notes"};
    QJsonObject data{{"path", paper.path}, {"document_id", paper.id}};
    if (context.arguments["save"].toBool()) {
        if (const QString problem = writeNotes(*document); !problem.isEmpty())
            throw ToolError{problem};
        data["notes_file"] = Notes::sidecarPath(paper.path);
    }
    return {document->notesMarkdown(), data};
}

Output getProfile(Context &context) {
    QStringList scopes;
    QString label;
    scopeOf(context, &scopes, &label);
    QJsonArray rows;
    QStringList lines{"Highlighters for " + label + ':'};
    for (const HighlightStyle &style : context.highlighters.resolved(scopes)) {
        rows.append(styleRow(style));
        lines.append(QStringLiteral("%1  %2  %3").arg(style.id, style.colour.name().toUpper(), style.meaning));
    }
    return {lines.join('\n'), {{"styles", rows}}};
}

Output setProfile(Context &context) {
    QStringList scopes;
    QString label;
    const QString scope = scopeOf(context, &scopes, &label);
    const QString id = context.need("style_id");
    const bool reset = context.arguments["reset"].toBool();
    const auto current = [&] {
        for (const HighlightStyle &style : context.highlighters.resolved(scopes))
            if (style.id == id)
                return style;
        throw ToolError{"there is no highlighter with that style_id; call get_highlight_profile first"};
    };
    current();
    if (reset && scope.isEmpty())
        throw ToolError{"'reset' is for a folder or a document; the library has nothing to go back to"};
    if (!reset && !context.has("color") && context.text("meaning").isEmpty())
        throw ToolError{"give 'color', 'meaning' or 'reset'"};
    if (reset)
        context.highlighters.clearOverride(id, scope);
    if (!reset && context.has("color"))
        context.highlighters.setColour(id, colourFrom(context.text("color")), scope);
    if (!reset && !context.text("meaning").isEmpty())
        context.highlighters.setMeaning(id, context.text("meaning"), scope);
    checkSaved(context.highlighters);
    context.tellWindow();
    const HighlightStyle style = current();
    return {QStringLiteral("For %1, %2 now means \"%3\".").arg(label, style.colour.name().toUpper(), style.meaning),
            {{"style", styleRow(style)}}};
}

Output addHighlighter(Context &context) {
    const QColor colour = colourFrom(context.need("color"));
    const QString meaning = context.need("meaning");
    context.highlighters.add();
    const QString id = context.highlighters.resolved({""}).constLast().id;
    context.highlighters.setColour(id, colour);
    context.highlighters.setMeaning(id, meaning);
    checkSaved(context.highlighters);
    context.tellWindow();
    const HighlightStyle style = context.highlighters.resolved({""}).constLast();
    return {QStringLiteral("Added %1, \"%2\", with style_id %3.").arg(style.colour.name().toUpper(), meaning, id),
            {{"style", styleRow(style)}}};
}

} // namespace

QList<Tool> Mcp::markTools() {
    const QJsonObject author{{"author", typed("string", "Who signs it. The connected client's name by default.")}};
    const QJsonObject inScope{{"scope", oneOf({"library", "folder", "document"},
                                              "Where the meaning holds. By default the document or folder given, else the library.")},
                              {"folder", typed("string", "Absolute path, for the folder scope.")}};
    const QJsonObject markId{{"id", typed("string", "A mark's id or short_id from list_highlights.")}};
    return {
        {"list_highlights",
         "Read what the reader marked",
         "Every highlight, underline, strikeout and note in a PDF as the file is now: the text it covers, its note and replies, page, colour "
         "and what the colour means. The best place to start when talking about a paper with its reader. Pass a revision back as "
         "since_revision to learn whether anything changed.",
         with(whichDocument(), {{"since_revision", typed("string", "A revision from an earlier call.")}}),
         {},
         Tool::Reads,
         listHighlights},
        {"add_highlight",
         "Highlight a passage",
         "Mark a passage on one page, with a note if given, inside the PDF itself. Case, spaces, line breaks and hyphens in the passage "
         "don't have to match. A passage found twice on the page is refused, so quote enough to name one place.",
         with(with(with(whichDocument(), whichColour()), author),
              {{"page", typed("integer", "Page number, from 1.")},
               {"text", typed("string", "The passage, as read_page gives it.")},
               {"kind", oneOf({"highlight", "underline", "strikeout"}, "highlight by default.")},
               {"note", typed("string", "A note on the passage.")}}),
         {"page", "text"},
         Tool::Writes,
         addHighlight},
        {"update_highlight",
         "Change a mark or answer its note",
         "Rewrite a mark's note, add a signed reply under it, or change its colour. To answer something the reader wrote, use reply, which "
         "keeps their note. An empty note clears it.",
         with(with(with(with(whichDocument(), whichColour()), author), markId),
              {{"note", typed("string", "The new note, in place of the old one.")},
               {"reply", typed("string", "A reply to add under the note.")}}),
         {"id"},
         Tool::Writes,
         updateHighlight},
        {"remove_highlight",
         "Remove a mark",
         "Remove one mark and its note from the PDF. The answer holds what was removed.",
         with(whichDocument(), markId),
         {"id"},
         Tool::Removes,
         removeHighlight},
        {"export_notes",
         "Export a paper's notes",
         "Every mark and note of a paper as Markdown. With save, it is also written beside the PDF as <name>-notes.md.",
         with(whichDocument(), {{"save", typed("boolean", "Write the notes file too. Off by default.")}}),
         {},
         Tool::Writes,
         exportNotes},
        {"get_highlight_profile",
         "Read what the colours mean",
         "The highlighters: style_id, colour and meaning, for the library or as one folder or paper sees them.",
         with(whichDocument(), inScope),
         {},
         Tool::Reads,
         getProfile},
        {"set_highlight_profile",
         "Change what a colour means",
         "Change a highlighter's colour or meaning, for the whole library or for one folder or paper only. reset goes back to the library's.",
         with(with(with(whichDocument(), inScope), whichColour()),
              {{"meaning", typed("string", "What the colour stands for.")},
               {"reset", typed("boolean", "Forget this folder's or paper's own setting.")}}),
         {"style_id"},
         Tool::Writes,
         setProfile},
        {"add_highlighter",
         "Add a highlighter",
         "Add a colour and its meaning to the library's highlighters.",
         {{"color", typed("string", "Six-digit hex such as #9B59B6.")}, {"meaning", typed("string", "What the colour stands for.")}},
         {"color", "meaning"},
         Tool::Writes,
         addHighlighter},
    };
}
