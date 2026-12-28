#include <QDir>
#include <QElapsedTimer>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "samples.h"
#include "scanner.h"

class ScannerTests : public QObject {
    Q_OBJECT

    static void write(const QString &path, const QByteArray &bytes) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(bytes);
    }

    static void pdf(const QString &path, const QString &title = "T", const QString &line = "words") {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QVERIFY(writeSample(path, {title, "A", {{line}}}));
    }

    static QStringList names(const Walk &walk, const QString &root) {
        QStringList out;
        for (const FoundFile &file : walk.files)
            out.append(file.path.mid(root.size() + 1));
        out.sort();
        return out;
    }

private slots:
    void initTestCase() { qRegisterMetaType<QList<Paper>>(); }

    void walksWhatMatters() {
        QTemporaryDir dir;
        const QString root = QDir(dir.path()).canonicalPath();
        for (const char *name : {"a.pdf", "B.PDF", "deep/er/c.pdf", ".hidden/d.pdf", ".e.pdf", "notes.txt"})
            write(root + '/' + name, "x");
        QVERIFY(QFile::link(root + "/a.pdf", root + "/link.pdf"));
        QVERIFY(QFile::link(root, root + "/loop"));
        const std::atomic<bool> stop = false;
        const Walk walk = walkSources({root, root + "/gone"}, true, stop);
        QCOMPARE(names(walk, root), (QStringList{"B.PDF", "a.pdf", "deep/er/c.pdf"}));
        QCOMPARE(walk.missingRoots, QStringList{root + "/gone"});
        QCOMPARE(walk.folders.size(), 3);
    }

    void followsGitignore() {
        QTemporaryDir dir;
        const QString root = QDir(dir.path()).canonicalPath();
        QDir(root).mkpath(".git");
        write(root + "/.gitignore", "build/\n*.tmp.pdf\n/top.pdf\ndocs/**/out.pdf\ndraft-?.pdf\n!draft-9.pdf\n");
        for (const char *name :
             {"build/a.pdf", "x.tmp.pdf", "top.pdf", "sub/top.pdf", "docs/a/b/out.pdf", "draft-1.pdf", "draft-9.pdf", "keep.pdf"})
            write(root + '/' + name, "x");
        write(root + "/sub/.gitignore", "local.pdf\n");
        write(root + "/sub/local.pdf", "x");
        const std::atomic<bool> stop = false;
        QCOMPARE(names(walkSources({root}, true, stop), root), (QStringList{"draft-9.pdf", "keep.pdf", "sub/top.pdf"}));
        QCOMPARE(names(walkSources({root + "/docs"}, true, stop), root), QStringList());
        QCOMPARE(walkSources({root}, false, stop).files.size(), 9);
    }

    void readsNewFilesAndFollowsChanges() {
        QTemporaryDir dir;
        const QString root = QDir(dir.path()).canonicalPath() + "/shelf";
        pdf(root + "/2019 one.pdf", "First Paper", "alpha beta");
        pdf(root + "/two.pdf", "untitled", "gamma");
        write(root + "/broken.pdf", "nope");
        Indexer indexer(dir.filePath("l.sqlite"));
        QSignalSpy updated(&indexer, &Indexer::updated);
        QSignalSpy removed(&indexer, &Indexer::removed);
        QSignalSpy moved(&indexer, &Indexer::moved);
        indexer.start();
        indexer.setSources({root}, true, true, true);
        QCOMPARE(updated.size(), 1);
        QHash<QString, Paper> papers;
        for (const Paper &paper : updated[0][0].value<QList<Paper>>())
            papers.insert(paper.fileName(), paper);
        QCOMPARE(papers.size(), 3);
        QCOMPARE(papers["2019 one.pdf"].title, "First Paper");
        QCOMPARE(papers["2019 one.pdf"].year, 2019);
        QCOMPARE(papers["two.pdf"].title, QString());
        QCOMPARE(papers["two.pdf"].shownTitle(), "two");
        QVERIFY(papers["broken.pdf"].unreadable);
        Library library(dir.filePath("l.sqlite"));
        QTRY_COMPARE(library.pathsMatchingText("alpha"), QStringList{root + "/2019 one.pdf"});
        QVERIFY(library.saveReadingPage(root + "/two.pdf", 1, 1));

        QVERIFY(QFile::rename(root + "/two.pdf", root + "/renamed.pdf"));
        QTRY_COMPARE(moved.size(), 1);
        QCOMPARE(library.readingPage(root + "/renamed.pdf"), 1);

        pdf(root + "/2019 one.pdf", "First Paper", "delta instead of the old words");
        QTRY_COMPARE(library.pathsMatchingText("delta"), QStringList{root + "/2019 one.pdf"});
        QCOMPARE(library.pathsMatchingText("alpha"), QStringList());

        pdf(root + "/later/three.pdf");
        QTRY_COMPARE(library.papers().size(), 4);
        QVERIFY(QFile::remove(root + "/broken.pdf"));
        QTRY_COMPARE(removed.size(), 1);
        QCOMPARE(library.papers().size(), 3);
    }

    void detailsYouWroteOutliveAnotherRead() {
        QTemporaryDir dir;
        const QString root = QDir(dir.path()).canonicalPath() + "/shelf";
        const QString path = root + "/one.pdf";
        pdf(path, "Printed Title", "alpha");
        Indexer indexer(dir.filePath("l.sqlite"));
        indexer.start();
        indexer.setSources({root}, true, true, true);
        Library library(dir.filePath("l.sqlite"));
        QVERIFY(library.saveDetails(path, "My Title", "Me", 1999));
        QSignalSpy updated(&indexer, &Indexer::updated);
        QTRY_COMPARE(library.textCount(), 1);
        pdf(path, "Printed Title", "another text, so the file is read again");
        QTRY_COMPARE(library.pathsMatchingText("another"), QStringList{path});
        QVERIFY(updated.size() >= 3);
        for (const QVariantList &signal : std::as_const(updated)) {
            const Paper paper = signal[0].value<QList<Paper>>().first();
            QCOMPARE(paper.title, "My Title");
            QCOMPARE(paper.author, "Me");
            QCOMPARE(paper.year, 1999);
        }
    }

    void renamingAsksForNoSecondReading() {
        QTemporaryDir dir;
        const QString root = QDir(dir.path()).canonicalPath() + "/shelf";
        pdf(root + "/one.pdf", "One", "alpha");
        pdf(root + "/two.pdf", "Two", "beta");
        Indexer indexer(dir.filePath("l.sqlite"));
        indexer.start();
        indexer.setSources({root}, true, true, true);
        Library library(dir.filePath("l.sqlite"));
        QTRY_COMPARE(library.textCount(), 2);
        const qint64 added = library.papers()[0].added;
        QVERIFY(library.saveReadingPage(root + "/one.pdf", 1, 1));
        QSignalSpy updated(&indexer, &Indexer::updated);
        QSignalSpy moved(&indexer, &Indexer::moved);
        QSignalSpy progress(&indexer, &Indexer::progress);
        indexer.interrupt([&] { indexer.moveFiles({{root + "/one.pdf", root + "/2001-uno.pdf"}}); });
        QTRY_COMPARE(updated.size(), 1);
        QCOMPARE(moved.size(), 1);
        QCOMPARE(updated[0][0].value<QList<Paper>>().first().year, 2001);
        QCOMPARE(updated[0][0].value<QList<Paper>>().first().added, added);
        QVERIFY(QFile::rename(root + "/two.pdf", root + "/dos.pdf"));
        QTRY_COMPARE(moved.size(), 2);
        QTest::qWait(700);
        QCOMPARE(updated.size(), 1);
        for (const QVariantList &step : std::as_const(progress))
            QVERIFY(step[0] != "read" && step[0] != "text");
        QCOMPARE(library.pathsMatchingText("alpha"), QStringList{root + "/2001-uno.pdf"});
        QCOMPARE(library.pathsMatchingText("beta"), QStringList{root + "/dos.pdf"});
        QCOMPARE(library.readingPage(root + "/2001-uno.pdf"), 1);
        indexer.interrupt([&] { indexer.undoMoves(); });
        QTRY_VERIFY(QFile::exists(root + "/one.pdf"));
        QTRY_COMPARE(library.lastMoves().size(), 0);
        QCOMPARE(library.papers().size(), 2);
    }

    void renamingDoesNotWaitForAWholeReading() {
        QTemporaryDir dir;
        const QString root = QDir(dir.path()).canonicalPath() + "/shelf";
        for (int i = 0; i < 300; ++i)
            pdf(root + QStringLiteral("/%1.pdf").arg(i));
        QThread thread;
        Indexer indexer(dir.filePath("l.sqlite"));
        indexer.moveToThread(&thread);
        QStringList order;
        connect(&indexer, &Indexer::updated, &indexer, [&](const QList<Paper> &papers) { order.append(QString::number(papers.size())); });
        connect(&indexer, &Indexer::moved, &indexer, [&] { order.append("moved"); });
        bool asked = false;
        connect(&indexer, &Indexer::progress, &indexer, [&](const QString &stage, int done) {
            if (stage == "read" && done == 64 && !std::exchange(asked, true))
                indexer.interrupt([&] { indexer.moveFiles({{root + "/299.pdf", root + "/last.pdf"}}); });
        });
        thread.start();
        QMetaObject::invokeMethod(&indexer, &Indexer::start);
        QMetaObject::invokeMethod(&indexer, &Indexer::setSources, QStringList{root}, true, false, false);
        Library library(dir.filePath("l.sqlite"));
        QTRY_COMPARE(library.papers().size(), 300);
        thread.quit();
        thread.wait();
        QCOMPARE(order.mid(0, 2), (QStringList{"64", "moved"}));
    }

    void anUnpluggedSourceKeepsItsPapers() {
        QTemporaryDir dir;
        const QString root = QDir(dir.path()).canonicalPath() + "/drive";
        pdf(root + "/a.pdf");
        Indexer indexer(dir.filePath("l.sqlite"));
        indexer.start();
        indexer.setSources({root}, true, false, false);
        QVERIFY(QDir().rename(root, root + "-away"));
        QSignalSpy missing(&indexer, &Indexer::sourcesMissing);
        QSignalSpy removed(&indexer, &Indexer::removed);
        indexer.rescan();
        QCOMPARE(missing[0][0].toStringList(), QStringList{root});
        QCOMPARE(removed.size(), 0);
        indexer.setSources({}, true, false, false);
        QCOMPARE(removed.size(), 1);
    }

    void tenThousandFilesAreWalkedQuickly() {
        QTemporaryDir dir;
        const QString root = QDir(dir.path()).canonicalPath();
        for (int i = 0; i < 100; ++i)
            QDir(root).mkpath(QString::number(i));
        for (int i = 0; i < 10000; ++i) {
            QFile file(QStringLiteral("%1/%2/%3.pdf").arg(root).arg(i % 100).arg(i));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        const std::atomic<bool> stop = false;
        QElapsedTimer timer;
        timer.start();
        QCOMPARE(walkSources({root}, true, stop).files.size(), 10000);
        qInfo("walk %lld ms", timer.elapsed());
        QVERIFY(timer.elapsed() < 500);
    }
};

QTEST_GUILESS_MAIN(ScannerTests)
#include "scanner_tests.moc"
