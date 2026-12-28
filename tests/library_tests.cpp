#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QTest>
#include <QThreadPool>

#include "library.h"

class LibraryTests : public QObject {
    Q_OBJECT

    static Paper paper(const QString &path, const QString &title = {}) {
        Paper paper;
        paper.path = path;
        paper.root = "/shelf";
        paper.title = title;
        paper.bytes = 10;
        paper.pages = 3;
        return paper;
    }

    static QString add(Library &library, const QString &path, const QString &title = {}, const QString &text = {}) {
        const Paper added = paper(path, title);
        const QString id = library.ensureDocument(added);
        library.saveFacts(added);
        if (!text.isEmpty())
            library.saveText(id, text);
        return id;
    }

private slots:
    void aNewLibraryOpensForEveryoneAtOnce() {
        for (int round = 0; round < 10; ++round) {
            QTemporaryDir dir;
            QThreadPool pool;
            pool.setMaxThreadCount(8);
            std::atomic<int> opened = 0;
            for (int i = 0; i < 8; ++i)
                pool.start([&] { opened += Library(dir.filePath("l.sqlite")).isOpen(); });
            pool.waitForDone();
            QCOMPARE(opened.load(), 8);
        }
    }

    void remembersPapers() {
        QTemporaryDir dir;
        const QString path = dir.filePath("deep/library.sqlite");
        {
            Library library(path);
            QVERIFY2(library.isOpen(), qPrintable(library.error()));
            const QString id = add(library, "/shelf/a.pdf", "A Title");
            QCOMPARE(add(library, "/shelf/a.pdf"), id);
        }
        Library library(path);
        const auto papers = library.papers();
        QCOMPARE(papers.size(), 1);
        QCOMPARE(papers[0].title, "A Title");
        QCOMPARE(papers[0].fileName(), "a.pdf");
        QVERIFY(papers[0].added > 0);
    }

    void findsTextWithItsPage() {
        QTemporaryDir dir;
        Library library(dir.filePath("l.sqlite"));
        add(library, "/shelf/a.pdf", "Logic", "## Page 1\n\nnothing here\n\n## Page 7\n\nthe halting problem is undecidable\n\n");
        add(library, "/shelf/b.pdf", "Cooking", "## Page 1\n\nhow to boil an egg\n\n");
        const auto hits = library.searchText("halting undecid", 10);
        QCOMPARE(hits.size(), 1);
        QCOMPARE(hits[0].path, "/shelf/a.pdf");
        QCOMPARE(hits[0].page, 7);
        QVERIFY(hits[0].snippet.contains("halting"));
        QCOMPARE(library.searchText("\"problem halting\"", 10).size(), 0);
        QCOMPARE(library.pathsMatchingText("egg"), QStringList{"/shelf/b.pdf"});
        QCOMPARE(library.searchText("\"*( AND", 10).size(), 0);
        QCOMPARE(library.textCount(), 2);
    }

    void aMovedFileKeepsItsHistory() {
        QTemporaryDir dir;
        Library library(dir.filePath("l.sqlite"));
        const QString id = add(library, "/shelf/old.pdf");
        QVERIFY(library.saveReadingPage("/shelf/old.pdf", 2, 3));
        QVERIFY(library.addBookmark("/shelf/old.pdf", 2, "Here"));
        QVERIFY(library.moveFile("/shelf/old.pdf", "/shelf/new.pdf"));
        QCOMPARE(library.documentAt("/shelf/new.pdf"), id);
        QCOMPARE(library.readingPage("/shelf/new.pdf"), 2);
        QCOMPARE(library.bookmarks("/shelf/new.pdf").size(), 1);
        QCOMPARE(library.documentAt("/shelf/old.pdf"), QString());
    }

    void bookmarksAreOnePerPage() {
        QTemporaryDir dir;
        Library library(dir.filePath("l.sqlite"));
        QVERIFY(library.addBookmark("/elsewhere/x.pdf", 4, "Page 4"));
        QVERIFY(library.addBookmark("/elsewhere/x.pdf", 4, "Again"));
        auto marks = library.bookmarks("/elsewhere/x.pdf");
        QCOMPARE(marks.size(), 1);
        QVERIFY(library.renameBookmark(marks[0].id, "Lemma"));
        QCOMPARE(library.bookmarks("/elsewhere/x.pdf")[0].label, "Lemma");
        QVERIFY(library.removeBookmark(marks[0].id));
        QVERIFY(library.bookmarks("/elsewhere/x.pdf").isEmpty());
        QVERIFY(library.papers().isEmpty());
    }

    void detailsTheUserTypedOutliveARescan() {
        QTemporaryDir dir;
        Library library(dir.filePath("l.sqlite"));
        add(library, "/shelf/a.pdf", "LaTeX Title");
        QVERIFY(library.saveDetails("/shelf/a.pdf", "The Real Title", "Ada", 1843));
        add(library, "/shelf/a.pdf", "LaTeX Title Again");
        const Paper paper = library.papers()[0];
        QCOMPARE(paper.title, "The Real Title");
        QCOMPARE(paper.author, "Ada");
        QCOMPARE(paper.year, 1843);
    }

    void tagsAreSharedRenamedAndMerged() {
        QTemporaryDir dir;
        Library library(dir.filePath("l.sqlite"));
        add(library, "/shelf/a.pdf");
        add(library, "/shelf/b.pdf");
        QVERIFY(library.changeTags("/shelf/a.pdf", {"Logic", " to   read ", "\"\""}, {}));
        QVERIFY(library.changeTags("/shelf/b.pdf", {"logic", "sets"}, {}));
        QCOMPARE(library.papers()[0].tags, (QStringList{"Logic", "to read"}));
        QCOMPARE(library.tagsByPath()["/shelf/b.pdf"], (QStringList{"Logic", "sets"}));

        QVERIFY(library.renameTag("sets", "Set theory"));
        QVERIFY(library.renameTag("logic", "LOGIC"));
        QCOMPARE(library.tagNames(), (QStringList{"LOGIC", "Set theory", "to read"}));
        QVERIFY(library.renameTag("set theory", "logic"));
        QCOMPARE(library.tagsByPath()["/shelf/b.pdf"], QStringList{"LOGIC"});
        QVERIFY(!library.renameTag("gone", "x"));

        QVERIFY(library.changeTags("/shelf/a.pdf", {}, {"TO READ", "never there"}));
        QCOMPARE(library.tagNames(), (QStringList{"LOGIC", "to read"}));
        QVERIFY(library.deleteTag("logic"));
        QVERIFY(library.tagsByPath().isEmpty());
        QCOMPARE(library.papers().size(), 2);
    }

    void aFailedTransactionChangesNothing() {
        QTemporaryDir dir;
        Library library(dir.filePath("l.sqlite"));
        QVERIFY(!library.transaction([&] {
            add(library, "/shelf/a.pdf");
            return false;
        }));
        QVERIFY(library.papers().isEmpty());
    }

    void tenThousandPapersStayQuick() {
        QTemporaryDir dir;
        Library library(dir.filePath("l.sqlite"));
        QVERIFY(library.transaction([&] {
            for (int i = 0; i < 10000; ++i)
                add(library, QStringLiteral("/shelf/%1/paper-%2.pdf").arg(i % 100).arg(i), QStringLiteral("Paper %1").arg(i),
                    QStringLiteral("## Page 1\n\nlemma %1 about compactness and theorem %2\n\n").arg(i).arg(i % 50));
            return true;
        }));
        QElapsedTimer timer;
        timer.start();
        QCOMPARE(library.papers().size(), 10000);
        const auto load = timer.restart();
        QCOMPARE(library.searchText("compactness theorem", 20).size(), 20);
        const auto search = timer.restart();
        qInfo("load %lld ms, search %lld ms", load, search);
        QVERIFY(load < 500);
        QVERIFY(search < 200);
    }
};

QTEST_GUILESS_MAIN(LibraryTests)
#include "library_tests.moc"
