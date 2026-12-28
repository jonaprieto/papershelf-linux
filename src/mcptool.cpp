#include "mcptool.h"

#include <QFileInfo>
#include <QRegularExpression>

#include "scanner.h"
#include "shelf.h"

namespace Mcp {

QJsonObject typed(const char *type, const QString &description) { return {{"type", QLatin1String(type)}, {"description", description}}; }

QJsonObject oneOf(const QStringList &values, const QString &description) {
    return {{"type", "string"}, {"enum", QJsonArray::fromStringList(values)}, {"description", description}};
}

QJsonObject with(QJsonObject base, const QJsonObject &more) {
    for (auto it = more.begin(); it != more.end(); ++it)
        base[it.key()] = it.value();
    return base;
}

QJsonObject whichDocument() {
    return {{"document_id", typed("string", "A document_id from another result. A title works too.")},
            {"path", typed("string", "Absolute path to a PDF. Wins over document_id.")}};
}

QJsonObject whichPart() {
    return {{"limit", typed("integer", "The most results to give.")}, {"cursor", typed("string", "next_cursor from an earlier result.")}};
}

QJsonObject listOf(const QString &description) {
    return {{"type", "array"}, {"items", QJsonObject{{"type", "string"}}}, {"description", description}};
}

QJsonObject whichFolder() { return {{"folder", typed("string", "Only papers under this folder of the library.")}}; }

QJsonObject describe(const Paper &paper) {
    QJsonObject row{{"document_id", paper.documentId},
                    {"path", paper.path},
                    {"title", paper.shownTitle()},
                    {"pages", paper.pages},
                    {"text_read", paper.indexed}};
    if (!paper.author.isEmpty())
        row["author"] = paper.author;
    if (paper.year)
        row["year"] = paper.year;
    if (!paper.tags.isEmpty())
        row["tags"] = QJsonArray::fromStringList(paper.tags);
    if (paper.page)
        row["reading_page"] = paper.page;
    if (paper.locked)
        row["needs_password"] = true;
    if (paper.unreadable)
        row["unreadable"] = true;
    return row;
}

QString oneLine(const Paper &paper) {
    QStringList facts{paper.shownTitle()};
    if (!paper.author.isEmpty())
        facts.append(paper.author);
    if (paper.year)
        facts.append(QString::number(paper.year));
    return QStringLiteral("%1 (%2 pages)\n    %3").arg(facts.join(", ")).arg(paper.pages).arg(paper.path);
}

Target target(Context &context, const QList<Paper> &papers, const QString &path, const QString &wanted) {
    if (path.isEmpty() && wanted.isEmpty())
        throw ToolError{"give 'path' or 'document_id'"};
    const QString real = path.isEmpty() ? QString() : QFileInfo(path).canonicalFilePath();
    if (!path.isEmpty() && (!QFileInfo(path).isAbsolute() || !QFileInfo(real).isFile()))
        throw ToolError{QStringLiteral("no such file: %1").arg(path)};
    QList<Paper> found;
    for (const Paper &paper : papers) {
        if (paper.path == real || (path.isEmpty() && (paper.documentId == wanted || paper.path == wanted))) {
            found = {paper};
            break;
        }
        if (path.isEmpty() && paper.shownTitle().compare(wanted, Qt::CaseInsensitive) == 0)
            found.append(paper);
    }
    if (!path.isEmpty())
        return found.isEmpty() ? Target{real, context.library.documentAt(real), {}} : Target{real, found[0].documentId, found[0]};
    if (found.isEmpty())
        throw ToolError{QStringLiteral("the library has no document '%1'; call list_documents or search_documents first").arg(wanted)};
    if (found.size() > 1) {
        QStringList paths;
        for (const Paper &paper : std::as_const(found))
            paths.append(paper.path);
        throw ToolError{QStringLiteral("%1 documents have that title; name one by its path:\n%2").arg(found.size()).arg(paths.join('\n'))};
    }
    if (!QFileInfo(found[0].path).isFile())
        throw ToolError{
            QStringLiteral("the file is no longer at %1; open PaperShelf so it can look again, or give its path").arg(found[0].path)};
    return {found[0].path, found[0].documentId, found[0]};
}

Target target(Context &context) { return target(context, context.library.papers(), context.text("path"), context.text("document_id")); }

QList<Target> targets(Context &context) {
    QList<Target> out;
    const QList<Paper> papers = context.library.papers();
    for (const QJsonValue wanted : context.arguments["documents"].toArray()) {
        const QString name = wanted.toString().trimmed();
        const bool isPath = name.startsWith('/');
        out.append(target(context, papers, isPath ? name : QString(), isPath ? QString() : name));
    }
    if (out.isEmpty())
        throw ToolError{"'documents' needs at least one document_id or path"};
    return out;
}

std::unique_ptr<Document> open(Context &context, const Target &target) {
    auto document = std::make_unique<Document>(target.path, target.id, context.settings, context.highlighters);
    if (!target.paper.path.isEmpty())
        document->setTitle(target.paper.shownTitle());
    QEventLoop wait;
    bool answered = false;
    QObject::connect(document.get(), &Document::loaded, &wait, [&] {
        answered = true;
        wait.quit();
    });
    QTimer::singleShot(60'000, &wait, &QEventLoop::quit);
    document->start();
    wait.exec();
    if (!answered)
        throw ToolError{"the PDF took more than a minute to open"};
    if (document->locked())
        throw ToolError{"that PDF needs a password, so its marks can't be read here"};
    if (!document->ready())
        throw ToolError{QStringLiteral("that PDF can't be read: %1").arg(document->error())};
    return document;
}

int cursorOf(const Context &context) {
    if (!context.has("cursor"))
        return 0;
    bool good = false;
    const int offset = context.text("cursor").toInt(&good);
    if (!good || offset < 0)
        throw ToolError{"'cursor' must be a next_cursor from an earlier result"};
    return offset;
}

std::function<bool(const Paper &)> folderFilter(const Context &context) {
    if (!context.has("folder") || context.text("folder").isEmpty())
        return [](const Paper &) { return true; };
    const QString folder = QFileInfo(context.text("folder")).canonicalFilePath();
    if (folder.isEmpty())
        throw ToolError{QStringLiteral("no such folder: %1").arg(context.text("folder"))};
    return [folder](const Paper &paper) { return paper.path.startsWith(folder + '/'); };
}

void narrow(Context &context, QList<Paper> &papers) {
    const PaperQuery query = PaperQuery::parse(context.text("query"));
    const auto inFolder = folderFilter(context);
    papers.removeIf([&](const Paper &paper) { return !inFolder(paper) || !query.matches(paper, Shelf::haystack(paper)); });
    if (!query.text.isEmpty()) {
        const QStringList paths = context.library.pathsMatchingText(query.text);
        const QSet<QString> matching(paths.begin(), paths.end());
        papers.removeIf([&](const Paper &paper) { return !matching.contains(paper.path); });
    }
}

QStringList words(const Context &context, const char *key) {
    QStringList out;
    for (const QJsonValue value : context.arguments[QLatin1String(key)].toArray())
        if (const QString name = Library::cleanTag(value.toString()); !name.isEmpty())
            out.append(name);
    return out;
}

} // namespace Mcp
