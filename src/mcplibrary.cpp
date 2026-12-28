#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>

#include <sys/stat.h>

#include "bibtex.h"
#include "mcptool.h"
#include "scanner.h"
#include "shelf.h"

using namespace Mcp;

namespace {

qint64 modifiedNow(const QString &path) {
    struct stat st{};
    return ::stat(QFile::encodeName(path).constData(), &st) == 0 ? qint64(st.st_mtim.tv_sec) * 1'000'000'000 + st.st_mtim.tv_nsec : 0;
}

QMap<int, QString> pagesIn(const QString &markdown) {
    QMap<int, QString> pages;
    static const QRegularExpression heading("^## Page (\\d+)\\n", QRegularExpression::MultilineOption);
    auto found = heading.globalMatch(markdown);
    int page = 0;
    qsizetype from = 0;
    while (found.hasNext()) {
        const auto match = found.next();
        if (page)
            pages[page] = markdown.mid(from, match.capturedStart() - from).trimmed();
        page = match.captured(1).toInt();
        from = match.capturedEnd();
    }
    if (page)
        pages[page] = markdown.mid(from).trimmed();
    return pages;
}

QMap<int, QString> readPages(Context &context, const Target &target) {
    if (target.paper.indexed && target.paper.modified == modifiedNow(target.path))
        return pagesIn(context.library.textOf(target.path, 2'000'000));
    const QString text = Indexer::readText(target.path, {});
    if (text.isEmpty())
        throw ToolError{"no text could be read; the PDF needs a password, is damaged, or is a scan with no text in it"};
    return pagesIn(text);
}

Output listDocuments(Context &context) {
    const int limit = context.number("limit", 100, 1, 500);
    const int offset = cursorOf(context);
    QList<Paper> papers = context.library.papers();
    int read = 0;
    for (const Paper &paper : std::as_const(papers))
        read += paper.indexed;
    const qsizetype total = papers.size();
    if (total == 0)
        throw ToolError{"the library is empty; the user adds folders of PDFs in PaperShelf"};
    narrow(context, papers);
    std::sort(papers.begin(), papers.end(), [](const Paper &a, const Paper &b) {
        return std::tuple(-a.opened, -a.added, a.path) < std::tuple(-b.opened, -b.added, b.path);
    });
    QJsonArray rows;
    QStringList lines{
        QStringLiteral("%1 documents in the library, %2 with their text read; %3 match.").arg(total).arg(read).arg(papers.size())};
    for (const Paper &paper : papers.mid(offset, limit)) {
        rows.append(describe(paper));
        lines.append(oneLine(paper));
    }
    QJsonObject data{{"total", total}, {"with_text", read}, {"matched", papers.size()}, {"documents", rows}};
    if (offset + limit < papers.size())
        data["next_cursor"] = QString::number(offset + limit);
    return {lines.join('\n'), data};
}

Output searchDocuments(Context &context) {
    PaperQuery query = PaperQuery::parse(context.need("query"));
    const QString words = query.text.isEmpty() ? query.words : query.text;
    if (Library::matchQuery(words).isEmpty())
        throw ToolError{"give some words to look for; list_documents finds papers by title, author or year alone"};
    query.terms.removeIf([](const PaperQuery::Term &term) { return term.field.isEmpty(); });
    const auto inFolder = folderFilter(context);
    const int limit = context.number("limit", 20, 1, 100);
    const int offset = cursorOf(context);
    QHash<QString, Paper> papers;
    int read = 0;
    int total = 0;
    for (const Paper &paper : context.library.papers()) {
        ++total;
        read += paper.indexed;
        if (inFolder(paper) && query.matches(paper, {}))
            papers.insert(paper.path, paper);
    }
    if (read == 0)
        throw ToolError{"no paper has had its text read yet; open PaperShelf, which reads it in the background"};
    int matched = 0;
    for (const QString &path : context.library.pathsMatchingText(words))
        matched += papers.contains(path);
    const bool narrowed = papers.size() < total;
    QList<TextHit> hits = context.library.searchText(words, narrowed ? 2000 : offset + limit);
    hits.removeIf([&](const TextHit &hit) { return !papers.contains(hit.path); });
    QJsonArray rows;
    QStringList lines{QStringLiteral("%1 documents matched.").arg(matched)};
    for (const TextHit &hit : hits.mid(offset, limit)) {
        QJsonObject row = describe(papers[hit.path]);
        const QString passage = QString(hit.snippet).remove(QChar(2)).remove(QChar(3));
        row["excerpt"] = passage;
        if (hit.page)
            row["page"] = hit.page;
        rows.append(row);
        lines.append(QStringLiteral("%1\n    p. %2: \"%3\"").arg(oneLine(papers[hit.path])).arg(hit.page).arg(passage));
    }
    if (read < total)
        lines.append(
            QStringLiteral("%1 of %2 documents have not had their text read, so they could not match.").arg(total - read).arg(total));
    QJsonObject data{{"matched", matched}, {"without_text", total - read}, {"documents", rows}};
    if (!rows.isEmpty() && offset + limit < matched)
        data["next_cursor"] = QString::number(offset + limit);
    return {lines.join('\n'), data};
}

Output readDocument(Context &context) {
    const Target paper = target(context);
    const QMap<int, QString> pages = readPages(context, paper);
    int first = 1;
    int last = std::numeric_limits<int>::max();
    if (const QString range = context.text("pages"); !range.isEmpty()) {
        static const QRegularExpression shape("^(\\d{1,7})(?:\\s*-\\s*(\\d{1,7}))?$");
        const auto match = shape.match(range);
        first = match.captured(1).toInt();
        last = match.captured(2).isEmpty() ? first : match.captured(2).toInt();
        if (!match.hasMatch() || first < 1 || last < first)
            throw ToolError{"'pages' looks like \"12\" or \"12-20\""};
    }
    QStringList parts;
    for (auto it = pages.lowerBound(first); it != pages.end() && it.key() <= last; ++it)
        parts.append(QStringLiteral("## Page %1\n\n%2").arg(it.key()).arg(it.value()));
    if (parts.isEmpty())
        throw ToolError{pages.isEmpty() ? QStringLiteral("that document has no text in it; it may be a scan")
                                        : QStringLiteral("those pages have no text; the last page with text is %1").arg(pages.lastKey())};
    const QString whole = parts.join("\n\n");
    const int most = context.number("max_characters", 200'000, 1, 2'000'000);
    const bool cut = whole.size() > most;
    return {cut ? whole.left(most) + QStringLiteral("\n\n[cut at %1 characters; ask for fewer pages]").arg(most) : whole,
            {{"path", paper.path}, {"document_id", paper.id}, {"truncated", cut}}};
}

Output readPage(Context &context) {
    const Target paper = target(context);
    const QMap<int, QString> pages = readPages(context, paper);
    const int page = context.page(std::max(paper.paper.pages, pages.isEmpty() ? 0 : pages.lastKey()));
    if (!pages.contains(page))
        throw ToolError{QStringLiteral("page %1 has no text; it may be a picture").arg(page)};
    return {pages[page], {{"path", paper.path}, {"document_id", paper.id}, {"page", page}}};
}

QJsonObject bookmarkRow(const Bookmark &bookmark) { return {{"id", bookmark.id}, {"page", bookmark.page}, {"label", bookmark.label}}; }

Output listBookmarks(Context &context) {
    const Target paper = target(context);
    QJsonArray rows;
    QStringList lines;
    for (const Bookmark &bookmark : context.library.bookmarks(paper.path)) {
        rows.append(bookmarkRow(bookmark));
        lines.append(QStringLiteral("p. %1 (id %2): %3").arg(bookmark.page).arg(bookmark.id).arg(bookmark.label));
    }
    return {lines.isEmpty() ? QStringLiteral("No bookmarks in %1.").arg(paper.path) : lines.join('\n'),
            {{"document_id", paper.id}, {"path", paper.path}, {"bookmarks", rows}}};
}

Bookmark findBookmark(Context &context, const Target &paper) {
    const qint64 id = context.number("id", 0, 0, std::numeric_limits<int>::max());
    for (const Bookmark &bookmark : context.library.bookmarks(paper.path))
        if (bookmark.id == id)
            return bookmark;
    throw ToolError{"that document has no bookmark with that id; call list_bookmarks first"};
}

Output addBookmark(Context &context) {
    const Target paper = target(context);
    const auto document = open(context, paper);
    const int page = context.page(document->pageCount());
    const QString label = context.text("label").isEmpty()
                              ? QCoreApplication::translate("Backend", "Page %1").arg(document->pageLabel(page - 1))
                              : context.text("label");
    if (!context.library.addBookmark(paper.path, page, label))
        throw ToolError{context.library.error()};
    context.tellWindow();
    for (const Bookmark &bookmark : context.library.bookmarks(paper.path))
        if (bookmark.page == page)
            return {QStringLiteral("Page %1 is bookmarked as \"%2\".").arg(page).arg(bookmark.label),
                    {{"bookmark", bookmarkRow(bookmark)}}};
    throw ToolError{"the bookmark was not saved"};
}

Output renameBookmark(Context &context) {
    const Target paper = target(context);
    Bookmark bookmark = findBookmark(context, paper);
    bookmark.label = context.need("label");
    if (!context.library.renameBookmark(bookmark.id, bookmark.label))
        throw ToolError{context.library.error()};
    context.tellWindow();
    return {QStringLiteral("The bookmark on page %1 is now \"%2\".").arg(bookmark.page).arg(bookmark.label),
            {{"bookmark", bookmarkRow(bookmark)}}};
}

Output removeBookmark(Context &context) {
    const Target paper = target(context);
    const Bookmark bookmark = findBookmark(context, paper);
    if (!context.library.removeBookmark(bookmark.id))
        throw ToolError{context.library.error()};
    context.tellWindow();
    return {QStringLiteral("Removed the bookmark on page %1.").arg(bookmark.page), {{"bookmark", bookmarkRow(bookmark)}}};
}

Output listTags(Context &context) {
    QHash<QString, int> counts;
    for (const Paper &paper : context.library.papers())
        for (const QString &tag : paper.tags)
            ++counts[tag];
    QJsonArray rows;
    QStringList lines;
    for (const QString &name : context.library.tagNames()) {
        rows.append(QJsonObject{{"name", name}, {"documents", counts.value(name)}});
        lines.append(QStringLiteral("%1 (%2)").arg(name).arg(counts.value(name)));
    }
    return {lines.isEmpty() ? QStringLiteral("The library has no tags yet.") : lines.join('\n'), {{"tags", rows}}};
}

Output setTags(Context &context) {
    const QStringList add = words(context, "add");
    const QStringList remove = words(context, "remove");
    if (add.isEmpty() && remove.isEmpty())
        throw ToolError{"give 'add', 'remove', or both"};
    const QList<Target> papers = targets(context);
    const QHash<QString, QStringList> before = context.library.tagsByPath();
    if (!context.library.transaction([&] {
            return std::all_of(papers.begin(), papers.end(),
                               [&](const Target &paper) { return context.library.changeTags(paper.path, add, remove); });
        }))
        throw ToolError{QStringLiteral("no tag was changed: %1").arg(context.library.error())};
    const QHash<QString, QStringList> after = context.library.tagsByPath();
    int added = 0;
    int removed = 0;
    QJsonArray rows;
    for (const Target &paper : papers) {
        const QStringList had = before.value(paper.path);
        const QStringList has = after.value(paper.path);
        added += int(std::count_if(has.begin(), has.end(), [&](const QString &tag) { return !had.contains(tag); }));
        removed += int(std::count_if(had.begin(), had.end(), [&](const QString &tag) { return !has.contains(tag); }));
        rows.append(QJsonObject{{"path", paper.path}, {"tags", QJsonArray::fromStringList(has)}});
    }
    context.tellWindow();
    return {QStringLiteral("%1 documents: %2 tags added, %3 removed.").arg(papers.size()).arg(added).arg(removed),
            {{"added", added}, {"removed", removed}, {"documents", rows}}};
}

Output bibliography(Context &context) {
    BibStyle style = BibStyle::from(context.settings);
    style.completeOnly = false;
    if (context.has("standard")) {
        style.standard = context.text("standard");
        if (!QStringList{"biblatex", "classic"}.contains(style.standard))
            throw ToolError{"'standard' is biblatex or classic"};
    }
    const bool named = context.has("documents");
    if (named && (context.has("query") || context.has("folder")))
        throw ToolError{"give 'documents', or 'query' and 'folder', not both"};
    QList<Paper> papers;
    if (named) {
        for (const Target &paper : targets(context))
            papers.append(paper.paper);
    } else {
        papers = context.library.papers();
        narrow(context, papers);
    }
    if (papers.isEmpty())
        throw ToolError{"no paper matches"};
    constexpr int most = 500;
    if (papers.size() > most)
        throw ToolError{QStringLiteral("%1 papers match, and one bibliography holds %2 at most; narrow it with 'query' or 'folder'")
                            .arg(papers.size())
                            .arg(most)};
    const QList<Citation> citations = Bibtex::bibliography(papers, context.library.allBibtex(), style);
    QJsonArray rows;
    int incomplete = 0;
    for (const Citation &citation : citations) {
        incomplete += !citation.parsed || !citation.missing.isEmpty();
        rows.append(QJsonObject{{"path", citation.path},
                                {"key", citation.key},
                                {"kept", citation.kept},
                                {"parsed", citation.parsed},
                                {"missing", QJsonArray::fromStringList(citation.missing)}});
    }
    return {Bibtex::document(citations, style), {{"count", citations.size()}, {"incomplete", incomplete}, {"citations", rows}}};
}

Output setCitation(Context &context) {
    const Target paper = target(context);
    const auto entry = Bibtex::parse(context.need("bibtex"));
    if (!entry)
        throw ToolError{"'bibtex' must be one whole BibTeX entry and nothing else"};
    const BibStyle style = BibStyle::from(context.settings);
    const QString text = Bibtex::write(*entry, style);
    if (!context.library.saveBibtex(paper.path, text, "the model"))
        throw ToolError{QStringLiteral("the citation was not saved: %1").arg(context.library.error())};
    context.tellWindow();
    const QStringList missing = Bibtex::missing(*entry, style.standard);
    return {text, {{"path", paper.path}, {"key", entry->key}, {"missing", QJsonArray::fromStringList(missing)}}};
}

} // namespace

QList<Tool> Mcp::libraryTools() {
    const QString filter =
        "Terms: title:, author:, name:, folder:, tag:, year:>2019, pages:<30, size:>2mb, is:reading, text:<words inside>.";
    const QJsonObject bookmarkId{{"id", typed("integer", "A bookmark's id from list_bookmarks.")}};
    return {
        {"list_documents",
         "List documents",
         "What the library holds: every paper with its document_id, path, title, author, year and pages, the last opened first. "
         "Give a query to narrow it. " +
             filter,
         with(with({{"query", typed("string", "Words in the title, author or path, and terms such as author:milner year:>1990.")}},
                   whichFolder()),
              whichPart()),
         {},
         Tool::Reads,
         listDocuments},
        {"search_documents",
         "Search the text of every paper",
         "Full-text search over the text of the whole library, best match first. Each result quotes the passage and gives its page. "
         "All the words must be in the paper; put a phrase in quotes. Terms narrow it, as in: \"session types\" author:honda year:<2000. " +
             filter,
         with(with({{"query", typed("string", "Words, quoted phrases and terms.")}}, whichFolder()), whichPart()),
         {"query"},
         Tool::Reads,
         searchDocuments},
        {"read_document",
         "Read a document",
         "A paper's text, page by page.",
         with(whichDocument(), {{"pages", typed("string", "One page or a range, as \"12\" or \"12-20\". The whole paper by default.")},
                                {"max_characters", typed("integer", "Cut the text here. 200000 by default.")}}),
         {},
         Tool::Reads,
         readDocument},
        {"read_page",
         "Read one page",
         "The text of one page, for reading around a passage or quoting it exactly before add_highlight.",
         with(whichDocument(), {{"page", typed("integer", "Page number, from 1.")}}),
         {"page"},
         Tool::Reads,
         readPage},
        {"list_tags",
         "List tags",
         "Every tag in the library and how many papers carry it. For a tag's papers, give list_documents the query tag:\"name\".",
         {},
         {},
         Tool::Reads,
         listTags},
        {"set_tags",
         "Tag and untag papers",
         "Add and remove tags on any number of papers in one call. A tag that is new is created; look at list_tags first and reuse what fits. "
         "Either every paper is changed or none.",
         {{"documents", listOf("document_ids or absolute paths.")},
          {"add", listOf("Tags to add.")},
          {"remove", listOf("Tags to take off.")}},
         {"documents"},
         Tool::Writes,
         setTags},
        {"bibliography",
         "BibTeX for papers",
         "BibTeX for the papers named in documents, or for those that query and folder pick; for a tag, the query tag:\"name\". An entry the "
         "user kept is given as it is; the rest are made from the library's title, author and year. Says which required fields are missing. " +
             filter,
         with(whichFolder(),
              {{"documents", listOf("document_ids or absolute paths.")},
               {"query", typed("string", "Words in the title, author or path, and terms.")},
               {"standard", oneOf({"biblatex", "classic"}, "Whose required fields to check. The user's setting by default.")}}),
         {},
         Tool::Reads,
         bibliography},
        {"set_citation",
         "Keep a paper's BibTeX",
         "Keep one BibTeX entry as the paper's citation, in place of the one there. Use only what the paper or a registry says, and never "
         "invent a DOI, publisher, journal or page range. Look at bibliography first, and keep the key it gives unless asked.",
         with(whichDocument(), {{"bibtex", typed("string", "One whole BibTeX entry.")}}),
         {"bibtex"},
         Tool::Writes,
         setCitation},
        {"list_bookmarks", "List bookmarks", "The bookmarks of one paper, by page.", whichDocument(), {}, Tool::Reads, listBookmarks},
        {"add_bookmark",
         "Bookmark a page",
         "Bookmark a page. A page that has one already keeps it.",
         with(whichDocument(), {{"page", typed("integer", "Page number, from 1.")}, {"label", typed("string", "A name for it.")}}),
         {"page"},
         Tool::Writes,
         addBookmark},
        {"rename_bookmark",
         "Rename a bookmark",
         "Give a bookmark another name.",
         with(with(whichDocument(), bookmarkId), {{"label", typed("string", "The new name.")}}),
         {"id", "label"},
         Tool::Writes,
         renameBookmark},
        {"remove_bookmark",
         "Remove a bookmark",
         "Remove a bookmark. The PDF is not touched.",
         with(whichDocument(), bookmarkId),
         {"id"},
         Tool::Removes,
         removeBookmark},
    };
}
