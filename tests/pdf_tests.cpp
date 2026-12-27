#include <QDir>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QThreadPool>

#include "pdf.h"
#include "samples.h"

class PdfTests : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;

    QString sample(const QString &name, const Sample &sample) {
        const QString path = m_dir.filePath(name);
        writeSample(path, sample);
        return path;
    }

    static QByteArray bytes(const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    static Mark highlight(const QString &path, const QString &words, const QString &note = {}, int page = 0) {
        PdfFile file;
        file.open(path);
        const PageText text = file.text(page);
        const auto found = text.find(words);
        Mark mark;
        mark.page = page;
        mark.type = "Highlight";
        mark.colour = QColor("#FFD94D");
        mark.note = note;
        mark.author = "Ada";
        if (!found.isEmpty())
            mark.rects = text.lineRects(found.first().first, found.first().second);
        return mark;
    }

    static bool edit(const QString &path, QList<MarkEdit> edits, QString *error, QList<MarkEdit> *done = nullptr) {
        const bool good = PdfFile::edit(path, edits, error);
        if (done)
            *done = edits;
        return good;
    }

private slots:
    void readsPagesTextAndInfo() {
        const QString path = sample("a.pdf", {.title = "On Shelves", .author = "Ada L.", .pages = {{"First page", "second line"}, {"Another"}}});
        PdfFile file;
        QVERIFY(file.open(path));
        QCOMPARE(file.pageCount(), 2);
        QCOMPARE(file.pageSize(0), QSizeF(612, 792));
        QCOMPARE(file.info().title, "On Shelves");
        QCOMPARE(file.info().author, "Ada L.");
        QCOMPARE(file.info().year, 2021);
        QCOMPARE(file.text(0).text.simplified(), "First page second line");
        QCOMPARE(file.render(0, 0.5).size(), QSize(306, 396));
    }

    void refusesWhatIsNotAPdf() {
        QFile junk(m_dir.filePath("junk.pdf"));
        QVERIFY(junk.open(QIODevice::WriteOnly));
        junk.write("not a pdf at all");
        junk.close();
        PdfFile file;
        QVERIFY(!file.open(junk.fileName()));
        QVERIFY(!file.open(m_dir.filePath("missing.pdf")));
    }

    void findsTextAcrossLinesAndHyphens() {
        PdfFile file;
        QVERIFY(file.open(sample("find.pdf", {.pages = {{"The halting prob-", "lem is undecidable", "in general"}}})));
        const PageText text = file.text(0);
        QCOMPARE(text.find("HALTING PROBLEM is").size(), 1);
        QCOMPARE(text.find("undecidable in").size(), 1);
        QCOMPARE(text.find("nowhere").size(), 0);
        const auto hit = text.find("problem").first();
        QCOMPARE(text.lineRects(hit.first, hit.second).size(), 2);
        QCOMPARE(text.passage(hit.first, hit.second), "prob-lem");
        const auto word = text.wordAt(text.text.indexOf("undecidable") + 3);
        QCOMPARE(text.passage(word.first, word.second), "undecidable");
    }

    void addsAMarkByAppending() {
        const QString path = sample("mark.pdf", {.pages = {{"Mark this passage please"}, {"Other"}}});
        const QByteArray before = bytes(path);
        QString error;
        QVERIFY2(edit(path, {{MarkEdit::Add, highlight(path, "this passage", QString::fromUtf8("señal"))}}, &error), qPrintable(error));
        QVERIFY(bytes(path).startsWith(before));
        QCOMPARE(QDir(m_dir.path()).entryList({".papershelf*"}, QDir::Files | QDir::Hidden).size(), 0);
        PdfFile file;
        QVERIFY(file.open(path));
        const QList<Mark> marks = file.marks();
        QCOMPARE(marks.size(), 1);
        QCOMPARE(marks[0].quoted, "this passage");
        QCOMPARE(marks[0].note, QString::fromUtf8("señal"));
        QCOMPARE(marks[0].author, "Ada");
        QCOMPARE(marks[0].colour.name().toUpper(), "#FFD94D");
        QCOMPARE(marks[0].shortId.size(), 6);
        QVERIFY(marks[0].modified.isValid());
    }

    void theIdSurvivesANewColourAndNote() {
        const QString path = sample("id.pdf", {.pages = {{"Keep my name stable"}}});
        QString error;
        QVERIFY(edit(path, {{MarkEdit::Add, highlight(path, "my name")}}, &error));
        auto only = [&] {
            PdfFile file;
            file.open(path);
            return file.marks().value(0);
        };
        const Mark first = only();
        Mark changed = first;
        changed.colour = QColor("#8CC7FF");
        QVERIFY2(edit(path, {{MarkEdit::Recolour, changed}}, &error), qPrintable(error));
        changed.note = "now with a note";
        QVERIFY2(edit(path, {{MarkEdit::Note, changed}}, &error), qPrintable(error));
        const Mark last = only();
        QCOMPARE(last.id, first.id);
        QCOMPARE(last.shortId, first.shortId);
        QCOMPARE(last.colour.name().toUpper(), "#8CC7FF");
        QCOMPARE(last.note, "now with a note");
        QCOMPARE(last.quoted, "my name");
        QVERIFY(edit(path, {{MarkEdit::Remove, last}}, &error));
        QVERIFY(only().id.isEmpty());
        QVERIFY(edit(path, {{MarkEdit::Add, last}}, &error));
        QCOMPARE(only().id, first.id);
    }

    void aNewMarkComesBackWithItsId() {
        const QString path = sample("newid.pdf", {.pages = {{"Twice in the same place"}}});
        QString error;
        QList<MarkEdit> first, second;
        QVERIFY(edit(path, {{MarkEdit::Add, highlight(path, "same")}}, &error, &first));
        QVERIFY(edit(path, {{MarkEdit::Add, highlight(path, "same")}}, &error, &second));
        PdfFile file;
        QVERIFY(file.open(path));
        const QList<Mark> marks = file.marks();
        QCOMPARE(marks.size(), 2);
        QCOMPARE(first[0].mark.id, marks[0].id);
        QCOMPARE(second[0].mark.id, marks[1].id);
        QVERIFY(second[0].mark.id.endsWith("-2"));
        QVERIFY(edit(path, {second[0].inverse()}, &error));
        file.close();
        QVERIFY(file.open(path));
        QCOMPARE(file.marks().value(0).id, first[0].mark.id);
    }

    void aMarkIsDrawnOnThePage() {
        const QString path = sample("draw.pdf", {.pages = {{"Colour behind these words"}}});
        const Mark mark = highlight(path, "behind these");
        QString error;
        QVERIFY(edit(path, {{MarkEdit::Add, mark}}, &error));
        PdfFile file;
        QVERIFY(file.open(path));
        const QImage page = file.render(0, 2);
        const QPointF corner = mark.rects[0].topLeft() + QPointF(1, 1);
        QCOMPARE(page.pixelColor((corner * 2).toPoint()).name().toUpper(), "#FFD94D");
        QCOMPARE(page.pixelColor(10, 10), QColor(Qt::white));
    }

    void marksOnARotatedPageLandOnTheirWords() {
        const QString path = sample("rotated.pdf", {.pages = {{"Turned on its side"}}, .rotate = 90});
        QString error;
        QVERIFY(edit(path, {{MarkEdit::Add, highlight(path, "on its")}}, &error));
        PdfFile file;
        QVERIFY(file.open(path));
        QCOMPARE(file.pageSize(0), QSizeF(792, 612));
        QCOMPARE(file.marks().value(0).quoted, "on its");
    }

    void anotherProgramsMarkIsKept() {
        const QString path = sample("both.pdf", {.pages = {{"Mine and theirs together"}}});
        const Mark mine = highlight(path, "Mine");
        const Mark theirs = highlight(path, "theirs");
        QString error;
        QVERIFY(edit(path, {{MarkEdit::Add, theirs}}, &error));
        QVERIFY(edit(path, {{MarkEdit::Add, mine}}, &error));
        PdfFile file;
        QVERIFY(file.open(path));
        QCOMPARE(file.marks().size(), 2);
    }

    void aFailedEditLeavesTheFileAlone() {
        const QString path = sample("fail.pdf", {.pages = {{"Leave me be"}}});
        const QByteArray before = bytes(path);
        Mark gone = highlight(path, "me");
        gone.id = "1-nothere";
        QString error;
        QVERIFY(!edit(path, {{MarkEdit::Remove, gone}}, &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(bytes(path), before);
        QVERIFY(QFile::setPermissions(path, QFile::ReadOwner));
        QVERIFY(!edit(path, {{MarkEdit::Add, highlight(path, "Leave")}}, &error));
        QCOMPARE(bytes(path), before);
        QCOMPARE(QDir(m_dir.path()).entryList({".papershelf*"}, QDir::Files | QDir::Hidden).size(), 0);
    }

    void aSymlinkStaysASymlink() {
        const QString path = sample("real.pdf", {.pages = {{"Follow the link"}}});
        const QString link = m_dir.filePath("link.pdf");
        QVERIFY(QFile::link(path, link));
        QString error;
        QVERIFY(edit(link, {{MarkEdit::Add, highlight(path, "link")}}, &error));
        QVERIFY(QFileInfo(link).isSymLink());
        PdfFile file;
        QVERIFY(file.open(path));
        QCOMPARE(file.marks().size(), 1);
    }

    void identifiersMatchTheMacApp() {
        QCOMPARE(MarkIds::fullId(2, "Highlight", QRectF(72, 700.25, 120.5, 12)),
                 "3-" + [] {
                     quint64 hash = 0xcbf29ce484222325ULL;
                     for (const char byte : QByteArray("3|Highlight|72.0,700.2,120.5,12.0")) {
                         hash ^= quint8(byte);
                         hash *= 0x100000001b3ULL;
                     }
                     return QString::number(hash, 36);
                 }());
        Mark a, b;
        a.id = "1-abc";
        b.id = "1-abd";
        QList<Mark> marks{a, b};
        MarkIds::assignShortIds(marks);
        QVERIFY(marks[0].shortId != marks[1].shortId);
    }

    void threadsReadAtOnce() {
        const QString path = sample("threads.pdf", {.pages = {{"One"}, {"Two"}, {"Three"}, {"Four"}}});
        QList<QThread *> threads;
        std::atomic<int> good = 0;
        for (int i = 0; i < 4; ++i) {
            threads.append(QThread::create([&, i] {
                for (int round = 0; round < 20; ++round) {
                    PdfFile file;
                    if (file.open(path) && !file.render(i, 0.5).isNull() && !file.text(i).text.isEmpty())
                        ++good;
                }
            }));
            threads.last()->start();
        }
        for (QThread *thread : threads) {
            thread->wait();
            delete thread;
        }
        QCOMPARE(good.load(), 80);
    }

    void papersAreReadFromManyThreadsAtOnce() {
        QTemporaryDir dir;
        Sample sample;
        sample.shaded = true;
        sample.pages = QList<QStringList>(20, QStringList{"Shaded page"});
        QThreadPool pool;
        pool.setMaxThreadCount(16);
        std::atomic<int> read = 0;
        for (int i = 0; i < 160; ++i) {
            const QString path = dir.filePath(QStringLiteral("%1.pdf").arg(i));
            QVERIFY(writeSample(path, sample));
            pool.start([path, &read] {
                PdfFile file;
                file.open(path);
                for (int page = 0; page < file.pageCount(); ++page)
                    if (file.text(page).text.contains("Shaded page") && !file.render(page, 0.3).isNull())
                        ++read;
            });
        }
        pool.waitForDone();
        QCOMPARE(read.load(), 160 * 20);
    }
};

QTEST_MAIN(PdfTests)
#include "pdf_tests.moc"
