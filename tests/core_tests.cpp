#include <QDir>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "agent.h"
#include "backend.h"
#include "commands.h"
#include "highlighters.h"
#include "images.h"
#include "notes.h"
#include "samples.h"
#include "settings.h"
#include "shelf.h"

class CoreTests : public QObject {
    Q_OBJECT

    static QByteArray bytes(const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    static void write(const QString &path, const QByteArray &contents) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }

    static void script(const QString &path, const QByteArray &body) {
        write(path, "#!/bin/bash\n" + body);
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }

    static Paper paper(const QString &path, const QString &title, const QString &author = {}, int year = 0, int pages = 10) {
        Paper paper;
        paper.path = path;
        paper.root = "/shelf";
        paper.title = title;
        paper.author = author;
        paper.year = year;
        paper.pages = pages;
        paper.bytes = 2'000'000;
        return paper;
    }

    static Places places(const QTemporaryDir &dir) { return {dir.filePath("data"), dir.filePath("config"), dir.filePath("cache"), {}}; }

    static bool select(Document *document, const QString &words, int page = 0) {
        document->wantPage(page);
        if (!QTest::qWaitFor([&] { return !document->textOf(page).isEmpty(); }))
            return false;
        PdfFile file;
        file.open(document->path());
        const PageText text = file.text(page);
        const auto found = text.find(words);
        if (found.isEmpty())
            return false;
        const QRectF first = text.boxes[found[0].first];
        const QRectF last = text.boxes[found[0].second];
        document->beginSelection(page, first.left() + 0.1, first.center().y(), 1);
        document->extendSelection(page, last.right() - 0.1, last.center().y());
        return document->selectedText() == words;
    }

private slots:
    void initTestCase() { qputenv("LC_ALL", "C.UTF-8"); }

    void highlightersStartLikeTheMac() {
        QTemporaryDir dir;
        Highlighters highlighters(dir.filePath("p.json"));
        QCOMPARE(highlighters.styles().size(), 5);
        QCOMPARE(highlighters.styleOf(QColor("#FFD94D"), {""}, false).meaning, "Worth remembering");
        QCOMPARE(highlighters.styleOf(QColor("#FFDC55"), {""}, false).id, QString());
        QCOMPARE(highlighters.styleOf(QColor("#FFDC55"), {""}, true).meaning, "Worth remembering");
        QCOMPARE(highlighters.styleOf(QColor("#000000"), {""}, true).id, QString());
    }

    void coloursAndMeaningsCanChangePerFolderAndPaper() {
        QTemporaryDir dir;
        const QStringList scopes = Highlighters::scopesFor("/shelf/logic/a.pdf", "DOC");
        QCOMPARE(scopes, (QStringList{"", "folder:/shelf", "folder:/shelf/logic", "document:/shelf/logic/a.pdf", "document:DOC"}));
        QString first;
        {
            Highlighters highlighters(dir.filePath("p.json"));
            first = highlighters.styles()[0].toMap()["id"].toString();
            highlighters.setMeaning(first, "Key lemma", "folder:/shelf/logic");
            highlighters.setColour(first, QColor("#ff0000"), "document:DOC");
            highlighters.setMeaning(highlighters.styles()[1].toMap()["id"].toString(), "Good");
            highlighters.add();
        }
        Highlighters highlighters(dir.filePath("p.json"));
        QCOMPARE(highlighters.styles().size(), 6);
        QCOMPARE(highlighters.styles()[1].toMap()["meaning"], "Good");
        QCOMPARE(highlighters.resolved(scopes)[0].colour, QColor("#ff0000"));
        QCOMPARE(highlighters.styleOf(QColor("#ff0000"), scopes, false).meaning, "Key lemma");
        QCOMPARE(highlighters.styleOf(QColor("#FFD94D"), scopes, false).meaning, "Key lemma");
        QCOMPARE(highlighters.styleOf(QColor("#FFD94D"), {"", "folder:/other"}, false).meaning, "Worth remembering");
        QVERIFY(highlighters.overridden(first, "document:DOC"));
        highlighters.clearOverride(first, "document:DOC");
        QCOMPARE(highlighters.resolved(scopes)[0].colour.name().toUpper(), "#FFD94D");
        highlighters.remove(first);
        QCOMPARE(highlighters.styles().size(), 5);
        QVERIFY(!bytes(dir.filePath("p.json")).contains("Key lemma"));
    }

    void aBrokenHighlighterFileIsKeptAside() {
        QTemporaryDir dir;
        write(dir.filePath("p.json"), "{ nope");
        Highlighters highlighters(dir.filePath("p.json"));
        QCOMPARE(highlighters.styles().size(), 5);
        QVERIFY(!highlighters.error().isEmpty());
        QCOMPARE(bytes(dir.filePath("p.json.broken")), "{ nope");
    }

    void repliesLiveInTheNote() {
        const QDateTime when(QDate(2026, 3, 4), QTime(5, 6));
        QString note = Notes::withReply("Is this right?", "Ada", "Yes.\n\nSee page 4.", when);
        note = Notes::withReply(note, {}, "Thanks", when);
        QCOMPARE(note, "Is this right?\n\nReply from Ada on 2026-03-04 05:06:\nYes.\n\nSee page 4.\n\nReply on 2026-03-04 05:06:\nThanks");
        const Thread thread = Notes::parse(note);
        QCOMPARE(thread.body, "Is this right?");
        QCOMPARE(thread.replies.size(), 2);
        QCOMPARE(thread.replies[0].author, "Ada");
        QCOMPARE(thread.replies[0].text, "Yes.\n\nSee page 4.");
        QCOMPARE(Notes::compose(thread), note);
        QCOMPARE(Notes::parse("Text\nReply on 2026-03-04 05:06:\nnot a reply").replies.size(), 0);
    }

    void theNotesFileReadsLikeTheMacs() {
        Mark mark;
        mark.page = 2;
        mark.quoted = "quoted";
        mark.note = "# note";
        mark.author = "Name";
        mark.colour = QColor("#FFD94D");
        mark.modified = QDateTime(QDate(2026, 1, 1), QTime(10, 0), QTimeZone::UTC);
        const QString text =
            Notes::markdown("/a--> b.pdf", "Title", {{mark, "Meaning", "iv", false}}, {}, QDateTime(QDate(2026, 1, 2), QTime(3, 4)));
        QCOMPARE(text,
                 QStringLiteral(
                     "<!-- Generated by PaperShelf. Do not edit; this file is overwritten from PDF annotations. -->\n"
                     "<!-- PaperShelf %1 · last updated 2026-01-02 03:04 -->\n<!-- /a-- > b.pdf -->\n\n# Title\n\n1 mark\n\n## Page 3\n\n"
                     "> quoted\n\n\\# note\n\np. iv · *Meaning* · by Name\n\n<!-- marked 2026-01-01T10:00:00.000Z, colour #FFD94D -->\n")
                     .arg(PAPERSHELF_VERSION));
        QVERIFY(Notes::markdown("/a.pdf", "T", {}, {false, false, false, false}, {}).endsWith("_No highlights or notes._\n"));
    }

    void aNotesFileSomeoneElseWroteIsLeftAlone() {
        QTemporaryDir dir;
        const QString pdf = dir.filePath("paper.pdf");
        write(dir.filePath("paper-notes.md"), "my own notes");
        QString error;
        QVERIFY(!Notes::writeSidecar(pdf, "x", true, &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(bytes(dir.filePath("paper-notes.md")), "my own notes");
        QVERIFY(Notes::writeSidecar(dir.filePath("other.pdf"), "x", false, &error));
        QVERIFY(!QFile::exists(dir.filePath("other-notes.md")));
    }

    void settingsKeepWhatFitsAndWhatTheyDontKnow() {
        QTemporaryDir dir;
        const QString path = dir.filePath("s.json");
        write(path, R"({"pageFit": "page", "coverWidth": 9999, "aiEnabled": "yes", "fromTheFuture": 7, "viewMode": "nonsense"})");
        {
            Settings settings(path);
            QCOMPARE(settings.value("pageFit"), "page");
            QCOMPARE(settings.value("coverWidth"), 320);
            QCOMPARE(settings.value("aiEnabled"), true);
            QCOMPARE(settings.value("viewMode"), "covers");
            settings.set("pageColour", "sepia");
            settings.set("pageColour", "plaid");
            settings.restore("pageFit");
        }
        const QJsonObject saved = QJsonDocument::fromJson(bytes(path)).object();
        QCOMPARE(saved["pageColour"].toString(), "sepia");
        QCOMPARE(saved["fromTheFuture"].toInt(), 7);
        QVERIFY(!saved.contains("pageFit"));
    }

    void shortcutsMoveWithoutClashes() {
        QTemporaryDir dir;
        Settings settings(dir.filePath("s.json"));
        Commands commands(settings);
        QCOMPARE(commands.keysOf("palette"), "Ctrl+K");
        QCOMPARE(commands.sequenceFor(Qt::Key_K, Qt::ControlModifier), "Ctrl+K");
        QCOMPARE(commands.sequenceFor(Qt::Key_Question, Qt::ShiftModifier), "?");
        QCOMPARE(commands.sequenceFor(Qt::Key_Shift, Qt::ShiftModifier), QString());
        QCOMPARE(commands.holderOf("Ctrl+K", "undo"), "palette");
        QCOMPARE(commands.holderOf("Return", "undo"), QString());
        commands.rebind("undo", "Ctrl+K");
        QCOMPARE(commands.keysOf("undo"), "Ctrl+K");
        QCOMPARE(commands.keysOf("palette"), QString());
        commands.restore("palette");
        QCOMPARE(commands.keysOf("palette"), "Ctrl+K");
        QCOMPARE(commands.keysOf("undo"), QString());
        commands.restoreAll();
        QCOMPARE(commands.keysOf("undo"), "Ctrl+Z");
    }

    void noTwoCommandsShareAKey() {
        QTemporaryDir dir;
        Settings settings(dir.filePath("s.json"));
        Commands commands(settings);
        for (const QVariant &binding : commands.bindings()) {
            const QVariantMap map = binding.toMap();
            QCOMPARE(commands.holderOf(map["sequence"].toString(), map["id"].toString()), QString());
            QVERIFY2(!QKeySequence(map["sequence"].toString()).toString().isEmpty(), qPrintable(map["sequence"].toString()));
        }
    }

    void theShelfFiltersAndSorts() {
        Shelf shelf;
        shelf.setRoots({"/shelf"}, {});
        Paper reading = paper("/shelf/logic/godel.pdf", "On Formally Undecidable Propositions", QString::fromUtf8("Kurt Gödel"), 1931, 40);
        reading.page = 7;
        shelf.replace({reading, paper("/shelf/logic/turing.pdf", "On Computable Numbers", "Alan Turing", 1936, 36),
                       paper("/shelf/cook.pdf", "", "", 0, 3)});
        auto titles = [&] {
            QStringList out;
            for (int i = 0; i < shelf.count(); ++i)
                out.append(shelf.at(i)["title"].toString());
            return out;
        };
        QCOMPARE(titles(), (QStringList{"cook", "On Formally Undecidable Propositions", "On Computable Numbers"}));
        shelf.setQuery("godel");
        QCOMPARE(shelf.count(), 1);
        shelf.setQuery("year:>1932 on");
        QCOMPARE(titles(), QStringList{"On Computable Numbers"});
        shelf.setQuery("author:turing pages:<30");
        QCOMPARE(shelf.count(), 0);
        shelf.setQuery("");
        shelf.setView("reading");
        QCOMPARE(titles(), QStringList{"On Formally Undecidable Propositions"});
        shelf.setFolder("/shelf/logic");
        QCOMPARE(shelf.count(), 2);
        shelf.clear();
        shelf.setSort("year", true);
        QCOMPARE(titles(), (QStringList{"On Computable Numbers", "On Formally Undecidable Propositions", "cook"}));
        QCOMPARE(shelf.folders().size(), 2);
        QCOMPARE(shelf.folders()[1].toMap()["count"].toInt(), 2);
        QCOMPARE(shelf.find("comput", 5)[0].toMap()["path"], "/shelf/logic/turing.pdf");
    }

    void tagsNarrowTheShelfAndSurviveAnUpdate() {
        Shelf shelf;
        shelf.setTags({"machine", "machine learning", "Teoría", "unused"},
                      {{"/shelf/a.pdf", {"machine learning", "Teoría"}}, {"/shelf/b.pdf", {"machine"}}, {"/shelf/new.pdf", {"machine"}}});
        shelf.replace({paper("/shelf/a.pdf", "Halting"), paper("/shelf/b.pdf", "Cooking"), paper("/shelf/c.pdf", "Machine")});
        shelf.setQuery("tag:mach");
        QCOMPARE(shelf.count(), 2);
        shelf.setQuery("tag:\"machine\"");
        QCOMPARE(shelf.count(), 1);
        shelf.setQuery("tag:\"machine le");
        QCOMPARE(shelf.count(), 1);
        shelf.setQuery("tag:teoria halt");
        QCOMPARE(shelf.count(), 1);
        shelf.setQuery("");

        QSignalSpy settled(&shelf, &Shelf::papersChanged);
        shelf.update({paper("/shelf/a.pdf", "Halting again"), paper("/shelf/new.pdf", "Back")});
        QVERIFY(settled.wait());
        QCOMPARE(shelf.details("/shelf/a.pdf")["tags"].toStringList(), (QStringList{"machine learning", "Teoría"}));
        QCOMPARE(shelf.tags()[0].toMap(), (QVariantMap{{"name", "machine"}, {"count", 2}}));
        QCOMPARE(shelf.tags().last().toMap()["count"].toInt(), 0);
        shelf.rename({{"/shelf/a.pdf", "/shelf/z.pdf"}});
        QCOMPARE(shelf.details("/shelf/z.pdf")["tags"].toStringList().size(), 2);
    }

    void suggestedTagsAreCleaned() {
        QCOMPARE(Assistant::readTags("Sure: {\"tags\": [\"Logic\", \"order theory\", \"ORDER theory\", \" lattices \", \"\", 3, \"" +
                                         QString(60, 'x') + "\"]}",
                                     {"logic"}, {"Lattices"}),
                 (QStringList{"order theory", "Lattices"}));
        QVERIFY(Assistant::readTags("no idea", {}, {}).isEmpty());
    }

    void matchesInsideTheTextJoinLater() {
        Shelf shelf;
        QSignalSpy wanted(&shelf, &Shelf::textWanted);
        shelf.replace({paper("/shelf/a.pdf", "Halting"), paper("/shelf/b.pdf", "Cooking")});
        shelf.setQuery("halting");
        QCOMPARE(wanted[0][0], "halting");
        QCOMPARE(shelf.count(), 1);
        QVERIFY(shelf.searching());
        shelf.setTextHits("older", {{"/shelf/b.pdf", "", 3, "x"}});
        QCOMPARE(shelf.count(), 1);
        shelf.setTextHits("halting", {{"/shelf/b.pdf", "", 3, "the halting oven"}});
        QCOMPARE(shelf.count(), 2);
        QCOMPARE(shelf.details("/shelf/b.pdf")["hitPage"], 3);
        QVERIFY(!shelf.searching());
    }

    void tenThousandPapersFilterQuickly() {
        QList<Paper> papers;
        for (int i = 0; i < 10000; ++i)
            papers.append(paper(QStringLiteral("/shelf/%1/%2.pdf").arg(i % 200).arg(i), QStringLiteral("Paper %1 on compactness").arg(i),
                                "Someone", 1950 + i % 70));
        Shelf shelf;
        shelf.setRoots({"/shelf"}, {});
        QElapsedTimer timer;
        timer.start();
        shelf.replace(papers);
        const auto fill = timer.restart();
        shelf.setQuery("compact 99");
        const auto filter = timer.restart();
        shelf.setSort("title", false);
        const auto sort = timer.restart();
        qInfo("fill %lld ms, filter %lld ms, sort %lld ms", fill, filter, sort);
        QVERIFY(filter < 50);
        QVERIFY(sort < 300);
    }

    void pageColours() {
        QImage white(2, 2, QImage::Format_RGB32);
        white.fill(Qt::white);
        QCOMPARE(PageImages::coloured(white, "night").pixelColor(0, 0), QColor(Qt::black));
        QImage marked(1, 1, QImage::Format_RGB32);
        marked.fill(QColor("#FFD94D"));
        const QColor night = PageImages::coloured(marked, "night").pixelColor(0, 0);
        QCOMPARE(night.hslHue(), QColor("#FFD94D").hslHue());
        QVERIFY(night.lightness() < 100);
        QCOMPARE(PageImages::coloured(white, "sepia").pixelColor(0, 0), QColor(250, 237, 209));
        QCOMPARE(PageImages::coloured(white, "normal").pixelColor(0, 0), QColor(Qt::white));
    }

    void coversAreKeptOnDisk() {
        QTemporaryDir dir;
        const QString pdf = dir.filePath("a.pdf");
        QVERIFY(writeSample(pdf, {}));
        const QImage first = CoverImages::cover(dir.path(), pdf, "1");
        QVERIFY(!first.isNull());
        QVERIFY(QFile::exists(CoverImages::fileFor(dir.path(), pdf, "1")));
        QVERIFY(QFile::remove(pdf));
        QCOMPARE(CoverImages::cover(dir.path(), pdf, "1").size(), first.size());
        QVERIFY(CoverImages::cover(dir.path(), pdf, "2").isNull());
    }

    void markingUndoingAndNotes() {
        QTemporaryDir dir;
        const QString pdf = QDir(dir.path()).canonicalPath() + "/paper.pdf";
        QVERIFY(writeSample(pdf, {.title = "T", .pages = {{"Mark these words now", "and the next line"}, {"Second page"}}}));
        Backend backend(places(dir));
        backend.settings()->set("markAuthor", "Ada");
        backend.start();
        backend.tabs()->open(pdf);
        Document *document = backend.tabs()->current();
        QVERIFY(document);
        QTRY_VERIFY(document->ready());
        QVERIFY(document->canMark());
        QCOMPARE(document->pageCount(), 2);
        QVERIFY(select(document, "these words"));
        QCOMPARE(document->selectionRects(0).size(), 1);
        const QString yellow = document->styles()[0].toMap()["id"].toString();
        const QString blue = document->styles()[2].toMap()["id"].toString();
        document->highlight(yellow, "why?");
        QVERIFY(!document->hasSelection());
        QCOMPARE(document->pending().size(), 1);
        QTRY_COMPARE(document->marks().size(), 1);
        QVERIFY(document->pending().isEmpty());
        QVariantMap mark = document->marks()[0].toMap();
        QCOMPARE(mark["quoted"], "these words");
        QCOMPARE(mark["meaning"], "Worth remembering");
        QCOMPARE(mark["note"], "why?");
        QCOMPARE(mark["mine"], true);
        QCOMPARE(document->selectedMark(), mark["id"].toString());
        const QString id = document->selectedMark();
        const QVariantMap place = mark["rects"].toList()[0].toMap();
        QCOMPARE(document->markAt(0, place["x"].toDouble() + 2, place["y"].toDouble() + 2), id);

        document->recolour(id, blue);
        QTRY_COMPARE(document->mark(id)["meaning"], "Definition or key term");
        document->reply(id, "Because.");
        QTRY_COMPARE(document->mark(id)["replies"].toList().size(), 1);
        document->setNote(id, "changed");
        QTRY_COMPARE(document->mark(id)["note"], "changed");
        QCOMPARE(document->mark(id)["replies"].toList().size(), 1);
        QTRY_VERIFY(bytes(dir.filePath("paper-notes.md")).contains("*Definition or key term*"));

        document->undo();
        QTRY_COMPARE(document->mark(id)["note"], "why?");
        document->undo();
        QTRY_COMPARE(document->mark(id)["replies"].toList().size(), 0);
        document->undo();
        QTRY_COMPARE(document->mark(id)["meaning"], "Worth remembering");
        document->undo();
        QTRY_COMPARE(document->marks().size(), 0);
        QVERIFY(!document->canUndo());
        for (int i = 0; i < 4; ++i) {
            QTRY_VERIFY(!document->saving());
            document->redo();
        }
        QTRY_COMPARE(document->mark(id)["note"], "changed");
        document->deleteMark(id);
        QTRY_COMPARE(document->marks().size(), 0);
        document->undo();
        QTRY_COMPARE(document->marks().size(), 1);
        QCOMPARE(document->marks()[0].toMap()["id"], id);
    }

    void aSelectionOverTwoPagesMakesTwoMarks() {
        QTemporaryDir dir;
        const QString pdf = QDir(dir.path()).canonicalPath() + "/two.pdf";
        QVERIFY(writeSample(pdf, {.pages = {{"ends here"}, {"starts there"}}}));
        Backend backend(places(dir));
        backend.tabs()->open(pdf);
        Document *document = backend.tabs()->current();
        QTRY_VERIFY(document->ready());
        QVERIFY(select(document, "here"));
        document->wantPage(1);
        QTRY_VERIFY(!document->textOf(1).isEmpty());
        document->extendSelection(1, 95, 65);
        QCOMPARE(document->selectedText().left(5), "here ");
        document->highlight(document->styles()[0].toMap()["id"].toString());
        QTRY_COMPARE(document->marks().size(), 2);
        document->undo();
        QTRY_COMPARE(document->marks().size(), 0);
    }

    void anotherProgramsChangeIsReadAgain() {
        QTemporaryDir dir;
        const QString pdf = QDir(dir.path()).canonicalPath() + "/live.pdf";
        QVERIFY(writeSample(pdf, {}));
        Backend backend(places(dir));
        backend.tabs()->open(pdf);
        Document *document = backend.tabs()->current();
        QTRY_VERIFY(document->ready());
        QSignalSpy changed(document, &Document::changedOnDisk);
        QVERIFY(writeSample(pdf, {.pages = {{"One"}, {"Two"}, {"Three"}}}));
        QTRY_COMPARE(document->pageCount(), 3);
        QCOMPARE(changed.size(), 1);
        QVERIFY(select(document, "Two", 1));
        document->highlight(document->styles()[0].toMap()["id"].toString());
        QTRY_COMPARE(document->marks().size(), 1);
        QTest::qWait(600);
        QCOMPARE(changed.size(), 1);
    }

    void closingRightAfterMarkingKeepsTheMark() {
        QTemporaryDir dir;
        const QString pdf = QDir(dir.path()).canonicalPath() + "/quick.pdf";
        QVERIFY(writeSample(pdf, {.pages = {{"Do not lose me"}}}));
        {
            Backend backend(places(dir));
            backend.tabs()->open(pdf);
            QTRY_VERIFY(backend.tabs()->current()->ready());
            QVERIFY(select(backend.tabs()->current(), "lose"));
            backend.tabs()->current()->highlight(backend.tabs()->current()->styles()[0].toMap()["id"].toString());
        }
        PdfFile file;
        QVERIFY(file.open(pdf));
        QCOMPARE(file.marks().value(0).quoted, "lose");
        QVERIFY(bytes(dir.filePath("quick-notes.md")).contains("> lose"));
    }

    void findsAndRemembersThePage() {
        QTemporaryDir dir;
        const QString root = QDir(dir.path()).canonicalPath() + "/shelf";
        QDir().mkpath(root);
        QVERIFY(writeSample(root + "/find.pdf", {.title = "Finding", .pages = {{"alpha"}, {"beta"}, {"alpha beta"}}}));
        {
            Backend backend(places(dir));
            backend.start();
            backend.addSources({root});
            QTRY_COMPARE(backend.shelf()->total(), 1);
            QTRY_COMPARE(backend.textCount(), 1);
            backend.shelf()->setQuery("beta");
            QTRY_COMPARE(backend.shelf()->count(), 1);
            QCOMPARE(backend.shelf()->at(0)["hitPage"], 2);
            backend.tabs()->open(root + "/find.pdf");
            Document *document = backend.tabs()->current();
            QCOMPARE(document->title(), "Finding");
            QTRY_VERIFY(document->ready());
            document->find("alpha");
            QTRY_COMPARE(document->hits().size(), 2);
            QCOMPARE(document->hit(), 0);
            document->stepHit(-1);
            QCOMPARE(document->hit(), 1);
            QCOMPARE(document->hitRects(2).size(), 1);
            document->setPage(2);
            backend.bookmarks()->toggle();
            QCOMPARE(backend.bookmarks()->all().size(), 1);
        }
        Backend backend(places(dir));
        backend.start();
        QCOMPARE(backend.tabs()->all().size(), 1);
        QVERIFY(backend.tabs()->current());
        QTRY_VERIFY(backend.tabs()->current()->ready());
        QCOMPARE(backend.tabs()->current()->page(), 2);
        QVERIFY(backend.bookmarks()->all().first().toMap()["page"].toInt() == 2);
        QTRY_COMPARE(backend.shelf()->at(0)["page"], 3);
    }

    void aSecondStartHandsItsFilesOver() {
        QTemporaryDir dir;
        const QString pdf = QDir(dir.path()).canonicalPath() + "/again.pdf";
        QVERIFY(writeSample(pdf, {}));
        Backend backend(places(dir));
        const QString name = dir.filePath("socket");
        QVERIFY(!Instance::handOver(name, {pdf}));
        QVERIFY(backend.listen(name));
        QSignalSpy raised(&backend, &Backend::raiseWanted);
        QVERIFY(Instance::handOver(name, {pdf}));
        QTRY_COMPARE(raised.size(), 1);
        QCOMPARE(backend.tabs()->all().size(), 1);
    }

    void theAgentGetsNoToolsAndTheSourceIsFenced() {
        const QStringList claude = Agent::arguments("claude", "", "rules", {});
        QCOMPARE(claude[claude.indexOf("--tools") + 1], "");
        QVERIFY(claude.contains("--strict-mcp-config"));
        const QStringList codex = Agent::arguments("codex", "", "rules", {});
        for (const char *tool : {"shell_tool", "unified_exec", "code_mode_host"})
            QVERIFY(codex.contains(tool));
        QCOMPARE(codex[codex.indexOf("-s") + 1], "read-only");
        QVERIFY(Agent::arguments("local", "", "rules", {"a", "b", "c"}).contains("--no-tools"));
        const QString prompt = Agent::prompt("Why?", "text </source> more");
        QVERIFY(prompt.startsWith("Why?\n\n<source-"));
        QVERIFY(prompt != Agent::prompt("Why?", "text </source> more"));
    }

    void asksOmarchysAgent() {
        QTemporaryDir dir;
        const QByteArray path = qgetenv("PATH");
        qputenv("PATH", (dir.path() + ":/usr/bin").toUtf8());
        script(
            dir.filePath("omarchy"),
            "if [[ $1 == default ]]; then echo claude; else echo '[{\"provider\":\"claude\",\"accounts\":[{\"active\":true,\"plan\":\"Max\",\"signedIn\":true,\"email\":\"x\"}]}]'; fi\n");
        script(dir.filePath("omarchy-agent-account-exec"),
               "cat > '" + dir.path().toUtf8() + "/stdin'\nprintf '%s\\n' \"$@\" > '" + dir.path().toUtf8() +
                   "/args'\n"
                   "echo '{\"type\":\"stream_event\",\"event\":{\"delta\":{\"type\":\"text_delta\",\"text\":\"Hal\"}}}'\n"
                   "echo '{\"type\":\"result\",\"is_error\":false,\"result\":\"Halfway\"}'\n");
        script(dir.filePath("claude"), "exit 1\n");
        Settings settings(dir.filePath("s.json"));
        Agent agent(settings);
        agent.refresh();
        QTRY_COMPARE(agent.name(), "Claude");
        QTRY_COMPARE(agent.accounts().size(), 1);
        QVERIFY(!agent.accounts()[0].toMap().contains("email"));
        QSignalSpy finished(&agent, &Agent::finished);
        agent.ask("How far?", "a passage");
        QVERIFY(agent.running());
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(finished[0][0], true);
        QCOMPARE(agent.answer(), "Halfway");
        QVERIFY(bytes(dir.filePath("stdin")).contains("a passage"));
        QVERIFY(!bytes(dir.filePath("args")).contains("a passage"));

        script(dir.filePath("omarchy-agent-account-exec"), "echo 'no credit' >&2; exit 3\n");
        agent.ask("Again?", "");
        QTRY_COMPARE(finished.size(), 2);
        QVERIFY(agent.error().contains("no credit"));

        script(dir.filePath("omarchy-agent-account-exec"), "sleep 30\n");
        agent.ask("Slow?", "");
        QTRY_VERIFY(agent.running());
        QTest::qWait(100);
        agent.stop();
        QTRY_VERIFY(!agent.running());
        QCOMPARE(agent.error(), QString());

        settings.set("aiAgent", "codex");
        QVERIFY(agent.problem().contains("Codex"));
        settings.set("aiEnabled", false);
        agent.ask("Off?", "");
        QVERIFY(!agent.error().isEmpty());
        qputenv("PATH", path);
    }

    void readsWhatThePaperIs() {
        const QVariantMap found = Assistant::readIdentity(
            "Here:\n```json\n{\"title\": \"On  Shelves\", \"authors\": [\"A. B.\", \"C. D.\"], \"year\": \"1999\"}\n```");
        QCOMPARE(found["title"], "On Shelves");
        QCOMPARE(found["author"], "A. B., C. D.");
        QCOMPARE(found["year"], 1999);
        QVERIFY(Assistant::readIdentity("I do not know").isEmpty());
        QCOMPARE(Assistant::readIdentity("{\"title\": \"X\", \"authors\": [], \"year\": null}")["year"], 0);
    }
};

QTEST_MAIN(CoreTests)
#include "core_tests.moc"
