#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>

#include "duplicates.h"
#include "files.h"
#include "mcptool.h"
#include "naming.h"
#include "pdf.h"

using namespace Mcp;

namespace {

Output findDuplicates(Context &context) {
    QList<Paper> papers = context.library.papers();
    const auto inFolder = folderFilter(context);
    papers.removeIf([&](const Paper &paper) { return !inFolder(paper) || !QFileInfo(paper.path).isFile(); });
    const QStringList dismissed = context.library.dismissedDuplicates();
    const std::atomic<bool> stop = false;
    const QList<Twins> groups = Copies::find(
        papers, [&](const QString &path) { return context.library.textOf(path, Copies::openingLength); }, Copies::marks,
        QSet<QString>(dismissed.begin(), dismissed.end()), stop);
    QJsonArray rows;
    QStringList lines{groups.isEmpty() ? QStringLiteral("No duplicates among %1 documents.").arg(papers.size())
                                       : QStringLiteral("%1 groups of duplicates.").arg(groups.size())};
    for (const Twins &group : groups) {
        const QString kind = QStringList{"identical", "same_text", "similar_name"}[group.kind];
        QJsonArray documents;
        lines.append(kind + ':');
        for (const Paper &paper : group.papers) {
            QJsonObject row = describe(paper);
            row["bytes"] = paper.bytes;
            if (group.marks.contains(paper.path))
                row["marks"] = group.marks[paper.path];
            documents.append(row);
            lines.append("    " + paper.path);
        }
        rows.append(QJsonObject{{"kind", kind}, {"documents", documents}});
    }
    return {lines.join('\n'), {{"groups", rows}}};
}

constexpr int proposalMinutes = 15;
constexpr int mostMoves = 500;

QString proposalPath(const Context &context, const QString &token) { return context.places.cache + "/proposals/" + token + ".json"; }

bool tooOld(const QFileInfo &proposal) { return proposal.lastModified() < QDateTime::currentDateTime().addSecs(-proposalMinutes * 60); }

QList<NewName> namesGiven(Context &context) {
    QList<NewName> out;
    const QList<Paper> papers = context.library.papers();
    for (const QJsonValue wanted : context.arguments["names"].toArray()) {
        const QString document = wanted["document"].toString().trimmed();
        const Target paper = target(context, papers, document.startsWith('/') ? document : QString(), document);
        if (paper.paper.path.isEmpty())
            throw ToolError{QStringLiteral("%1 is not in the library, so it can't be renamed from here").arg(document)};
        const QString name = Naming::safe(wanted["name"].toString());
        if (name.isEmpty())
            throw ToolError{QStringLiteral("the name for %1 is empty").arg(document)};
        NewName row;
        row.path = paper.path;
        row.to = paper.paper.folder() + '/' + name;
        if (row.to == row.path)
            continue;
        if (!Files::free(row.path, row.to) || std::ranges::count(out, row.to, &NewName::to) ||
            std::ranges::count(out, row.path, &NewName::path))
            throw ToolError{QStringLiteral("%1 is taken or asked for twice; pick another name").arg(row.to)};
        out.append(row);
    }
    return out;
}

Output proposeFileChanges(Context &context) {
    QList<NewName> names;
    if (context.has("names")) {
        names = namesGiven(context);
    } else {
        QList<Paper> papers;
        if (context.has("documents")) {
            for (const Target &paper : targets(context))
                if (!paper.paper.path.isEmpty())
                    papers.append(paper.paper);
        } else {
            papers = context.library.papers();
            narrow(context, papers);
        }
        NameStyle style = NameStyle::from(context.settings);
        if (context.has("pattern"))
            style.pattern = context.need("pattern");
        if (const QStringList unknown = Naming::unknown(style.pattern); !unknown.isEmpty())
            throw ToolError{
                QStringLiteral("the pattern has no field %1; the fields are %2").arg(unknown.first(), Naming::fields().join(", "))};
        papers.removeIf([](const Paper &paper) { return !QFileInfo(paper.path).isFile(); });
        names = Naming::plan(papers, context.library.allBibtex(), style);
    }
    if (names.size() > mostMoves)
        throw ToolError{
            QStringLiteral("%1 files would change; narrow it with folder or query to %2 or fewer").arg(names.size()).arg(mostMoves)};
    if (names.isEmpty())
        return {"Nothing would change: every name is already as asked.", {{"changes", QJsonArray()}}};

    QJsonArray changes;
    QJsonArray moves;
    QStringList lines{QStringLiteral("%1 files would change. Nothing has changed yet.").arg(names.size())};
    for (const NewName &name : std::as_const(names)) {
        QJsonObject row{{"from", name.path}, {"to", name.to}};
        lines.append(name.path + "\n    " + name.to.section('/', -1));
        moves.append(QJsonObject{{"from", name.path}, {"to", name.to}, {"stamp", QString::fromLatin1(PdfFile::stamp(name.path))}});
        if (!name.missing.isEmpty()) {
            row["unknown"] = QJsonArray::fromStringList(name.missing);
            lines.last() += "  (unknown: " + name.missing.join(", ") + ')';
        }
        if (name.guessedYear)
            row["year_from_file_data"] = true;
        changes.append(row);
    }
    const QString token = QUuid::createUuid().toString(QUuid::Id128);
    const QDir folder(QFileInfo(proposalPath(context, token)).absolutePath());
    folder.mkpath(".");
    for (const QFileInfo &old : folder.entryInfoList({"*.json"}, QDir::Files))
        if (tooOld(old))
            QFile::remove(old.filePath());
    QSaveFile file(proposalPath(context, token));
    const QByteArray bytes = QJsonDocument(moves).toJson(QJsonDocument::Compact);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        throw ToolError{QStringLiteral("the proposal could not be kept: %1").arg(file.errorString())};
    const bool allowed = context.settings.value("agentsRename").toBool();
    lines.append(
        allowed
            ? QStringLiteral("Show the user these names. To carry them out within %1 minutes, call apply_file_changes with token %2.")
                  .arg(proposalMinutes)
                  .arg(token)
            : QStringLiteral(
                  "The user has not let agents rename files, so this can't be carried out from here. They can turn it on in PaperShelf: Settings, AI, Let agents rename files."));
    return {lines.join('\n'), {{"changes", changes}, {"token", token}, {"allowed", allowed}}};
}

Output applyFileChanges(Context &context) {
    if (!context.settings.value("agentsRename").toBool())
        throw ToolError{
            "the user has not let agents rename files; they can turn it on in PaperShelf: Settings, AI, Let agents rename files"};
    static const QRegularExpression shape("^[0-9a-f]{32}$");
    const QString token = context.need("token");
    QFile file(shape.match(token).hasMatch() ? proposalPath(context, token) : QString());
    if (!file.open(QIODevice::ReadOnly) || tooOld(QFileInfo(file)))
        throw ToolError{"there is no such proposal, or it is too old; call propose_file_changes again"};
    QList<Move> moves;
    for (const QJsonValue row : QJsonDocument::fromJson(file.readAll()).array()) {
        const Move move{row["from"].toString(), row["to"].toString()};
        if (PdfFile::stamp(move.from) != row["stamp"].toString().toLatin1())
            throw ToolError{
                QStringLiteral("nothing was renamed: %1 changed since the proposal; call propose_file_changes again").arg(move.from)};
        if (!Files::free(move.from, move.to))
            throw ToolError{QStringLiteral("nothing was renamed: %1 is taken now; call propose_file_changes again").arg(move.to)};
        moves.append(move);
    }
    file.remove();
    QList<Move> done;
    const QStringList problems = context.library.moveFiles(moves, &done);
    context.tellWindow(true);
    QJsonArray rows;
    for (const Move &move : std::as_const(done))
        rows.append(QJsonObject{{"from", move.from}, {"to", move.to}});
    QString text = QStringLiteral("Renamed %1 of %2 files. The user can undo it in PaperShelf's library with Ctrl+Z.")
                       .arg(done.size())
                       .arg(moves.size());
    if (!problems.isEmpty())
        text += "\nLeft alone:\n" + problems.join('\n');
    return {text, {{"renamed", rows}, {"problems", QJsonArray::fromStringList(problems)}}};
}

} // namespace

QList<Tool> Mcp::fileTools() {
    return {
        {"find_duplicates",
         "Find duplicates",
         "Groups of papers that are copies of each other: identical files, the same opening pages under different bytes, or much the same file name. "
         "The first of each group is the one worth keeping. Changes nothing, and there is no tool that deletes: the user does that in PaperShelf.",
         {{"folder", typed("string", "Absolute path. Leave it out for the whole library.")}},
         {},
         Tool::Reads,
         findDuplicates},
        {"propose_file_changes",
         "Propose new file names",
         "Work out new names for PDFs in the library without changing any. Either give names, one for each document, or give a pattern for the "
         "documents that documents, query and folder pick. A pattern is text with fields in brackets: [title], [author], [year], [date], [journal], "
         "[publisher], [name] (the present name without its date), [folder], [counter], with modifiers such as [author:surname] and [title:max60]. "
         "The user's own pattern and naming rules apply when none is given. Returns the changes and a token.",
         with(whichFolder(),
              {{"names",
                QJsonObject{{"type", "array"},
                            {"description", "Names you chose yourself."},
                            {"items", QJsonObject{{"type", "object"},
                                                  {"properties", QJsonObject{{"document", typed("string", "document_id or absolute path.")},
                                                                             {"name", typed("string", "The new file name.")}}},
                                                  {"required", QJsonArray{"document", "name"}}}}}},
               {"documents", listOf("document_ids or absolute paths.")},
               {"query", typed("string", "Words in the title, author or path, and terms.")},
               {"pattern", typed("string", "Such as [author:surname]-[year]-[title:max60].")}}),
         {},
         Tool::Reads,
         proposeFileChanges},
        {"apply_file_changes",
         "Rename files as proposed",
         "Carry out a proposal from propose_file_changes, after the user agreed to the names. No file is ever replaced, a paper's notes file goes "
         "with it, and nothing is done if any file changed since. Works only when the user has let agents rename files.",
         {{"token", typed("string", "The token from propose_file_changes.")}},
         {"token"},
         Tool::Writes,
         applyFileChanges},
    };
}
