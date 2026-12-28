#include <QTemporaryDir>
#include <QTest>

#include "bibtex.h"
#include "files.h"
#include "naming.h"
#include "samples.h"

class NamingTests : public QObject {
    Q_OBJECT

    static Paper paper(const QString &path, const QString &title = {}, const QString &author = {}, int year = 0) {
        Paper paper;
        paper.path = path;
        paper.root = "/shelf";
        paper.title = title;
        paper.author = author;
        paper.year = year;
        return paper;
    }

    static QString name(const Paper &paper, const NameStyle &style, const QString &bibtex = {}) {
        return Naming::propose(paper, bibtex, style).to;
    }

    static void put(const QString &path, const QByteArray &bytes = "x") {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(bytes);
    }

    static QByteArray read(const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("missing");
    }

private slots:
    void datesAreFoundOnce_data() {
        QTest::addColumn<QString>("stem");
        QTest::addColumn<QString>("rest");
        QTest::addColumn<QString>("date");
        QTest::newRow("day") << "2024-06-30 invoice" << "invoice" << "2024-06";
        QTest::newRow("day first") << "invoice_30-06-2024" << "invoice" << "2024-06";
        QTest::newRow("month") << "2024-06-invoice" << "invoice" << "2024-06";
        QTest::newRow("year") << "invoice 2019" << "invoice" << "2019";
        QTest::newRow("longer number") << "part 120192" << "part 120192" << "";
        QTest::newRow("no month 13") << "2024-13-x" << "13-x" << "2024";
    }
    void datesAreFoundOnce() {
        QFETCH(QString, stem);
        QString date;
        QTEST(Naming::withoutDate(stem, &date), "rest");
        QTEST(date, "date");
    }

    void theStandardRules() {
        const NameStyle style{.pattern = "[date]-[name]"};
        QCOMPARE(name(paper("/shelf/My Paper (Final) 2019.pdf"), style), "2019-my-paper-(final).pdf");
        QCOMPARE(name(paper("/shelf/snake_case name.pdf"), style), "snake_case-name.pdf");
        QCOMPARE(name(paper("/shelf/taxes 2021/scan.pdf"), style), "2021-taxes-scan.pdf");
        QCOMPARE(name(paper("/shelf/bank/2020-03/12.pdf"), style), "2020-03-bank-12.pdf");
        QCOMPARE(name(paper("/shelf/order.pdf", "Order", "A", 1940), style), "1940-order.pdf");
        QVERIFY(Naming::propose(paper("/shelf/order.pdf", "Order", "A", 1940), {}, style).guessedYear);
        QCOMPARE(name(paper("/shelf/a: b? c.PDF"), style), "a-b-c.pdf");
        QCOMPARE(name(paper("/shelf/order.pdf"), style), "order.pdf");
    }

    void patternsAreFilledFromTheLibrary() {
        const Paper order = paper("/shelf/x.pdf", "The Theory of Order: A Primer", "Ada Birkhoff, Paul van der Berg", 1940);
        QCOMPARE(name(order, {.pattern = "[author:surname]-[year]-[title]"}), "birkhoff-1940-the-theory-of-order-a-primer.pdf");
        QCOMPARE(name(order, {.pattern = "[year]-[title:max14]"}), "1940-the-theory-of.pdf");
        QCOMPARE(name(order, {.pattern = "[title]", .noArticles = true}), "theory-of-order-a-primer.pdf");
        QCOMPARE(name(order, {.pattern = "[author:initials:upper] [title:titlecase]", .letters = "keep", .separator = "space"}),
                 "ABPVDB The Theory Of Order A Primer.pdf");
        QCOMPARE(name(order, {.pattern = "[title]", .longest = 12}), "the-theory.pdf");
        const Paper bare = paper("/shelf/x.pdf", "Order");
        const NewName made = Naming::propose(bare, {}, {.pattern = "[author:surname]-[year]-[title]"});
        QCOMPARE(made.to, "order.pdf");
        QCOMPARE(made.missing, (QStringList{"author", "year"}));
        QCOMPARE(name(paper("/shelf/x.pdf", "Ángulos y ñandúes"), {.pattern = "[title]", .noAccents = true}), "angulos-y-nandues.pdf");
        QCOMPARE(name(paper("/shelf/x.pdf", "Größe — 数学 x"), {.pattern = "[title]", .ascii = true}), "gr-e-x.pdf");
        QCOMPARE(name(paper("/shelf/x.pdf", "Hilbert's 10th (solved)"), {.pattern = "[title]", .noSymbols = true}),
                 "hilberts-10th-solved.pdf");
        QCOMPARE(name(paper("/shelf/x.pdf", "Order"), {.pattern = "\\[draft\\] [titel] [title]"}), "[draft] [titel] order.pdf");
        QCOMPARE(Naming::unknown("\\[draft\\] [titel] [title:big] [title]"), (QStringList{"[titel]", "[title:big]"}));
    }

    void aKeptCitationKnowsMoreThanTheFile() {
        const NameStyle style{.pattern = "[author:surname]-[year]-[journal]-[title]"};
        const QString entry =
            "@article{g, author={G{\\\"o}del, Kurt and Other, A.}, title={{\\\"U}ber {F}ormal \\& Unentscheidbare}, journal={Monatshefte}, year={1931}}";
        Paper scan = paper("/shelf/x.pdf", "microfilm 7", "scanner", 2004);
        QCOMPARE(name(scan, style, entry), "gödel-1931-monatshefte-über-formal-&-unentscheidbare.pdf");
        scan.edited = true;
        scan.title = "Mine";
        QCOMPARE(name(scan, style, entry), "scanner-2004-monatshefte-mine.pdf");
    }

    void latexBecomesPlainText() {
        QCOMPARE(Bibtex::plain("Erd\\H{o}s, P\\'al and \\c{C}elik and N\\~no {\\o}re"), "Erdős, Pál and Çelik and Nño øre");
        QCOMPARE(Bibtex::plain("The {TCP/IP} \\emph{Guide} \\& 50\\% more"), "The TCP/IP Guide & 50% more");
        QCOMPARE(Bibtex::plain(Bibtex::escape("a_b {c} 100% & #1")), "a_b {c} 100% & #1");
    }

    void namesAreSafe() {
        QCOMPARE(Naming::safe("../../etc/passwd"), "etc-passwd.pdf");
        QCOMPARE(Naming::safe(" .hidden.pdf"), "hidden.pdf");
        QCOMPARE(Naming::safe("..."), "");
        QCOMPARE(Naming::safe("a\nb"), "a-b.pdf");
        const QString longest = Naming::safe(QString(400, QChar(0x6570)));
        QVERIFY(longest.toUtf8().size() <= 244);
        QVERIFY(longest.endsWith(".pdf"));
    }

    void namesNeverMeet() {
        QTemporaryDir dir;
        const QString root = QDir(dir.path()).canonicalPath();
        for (const char *file : {"a.pdf", "b.pdf", "c.pdf", "order.pdf", "order-3-notes.md"})
            put(root + '/' + file);
        QList<Paper> papers;
        for (const char *file : {"a.pdf", "b.pdf", "c.pdf", "order.pdf"}) {
            Paper next = paper(root + '/' + file, "Order");
            next.root = root;
            papers.append(next);
        }
        QStringList names;
        for (const NewName &made : Naming::plan(papers, {}, {.pattern = "[title]"}))
            names.append(made.to.section('/', -1));
        QCOMPARE(names, (QStringList{"order-2.pdf", "order-4.pdf", "order-5.pdf"}));
        names.clear();
        for (const NewName &made : Naming::plan(papers, {}, {.pattern = "[title]_[counter]"}))
            names.append(made.to.section('/', -1));
        QCOMPARE(names, (QStringList{"order_2.pdf", "order_3.pdf", "order_4.pdf"}));
        papers[0].root = root + "/elsewhere";
        QCOMPARE(Naming::plan(papers, {}, {.pattern = "[title]"}).size(), 2);
        QCOMPARE(Naming::plan(papers, {}, {.pattern = "[title]"}, true).size(), 3);
    }

    void aMoveNeverReplacesAnything() {
        QTemporaryDir dir;
        const QString root = dir.path();
        put(root + "/a.pdf", "A");
        put(root + "/a-notes.md", "notes of a");
        put(root + "/b.pdf", "B");
        QVERIFY(!Files::move(root + "/a.pdf", root + "/b.pdf").isEmpty());
        QCOMPARE(read(root + "/b.pdf"), "B");
        QCOMPARE(read(root + "/a.pdf"), "A");
        put(root + "/c-notes.md", "older notes");
        QVERIFY(!Files::move(root + "/a.pdf", root + "/c.pdf").isEmpty());
        QCOMPARE(read(root + "/c-notes.md"), "older notes");
        QCOMPARE(Files::move(root + "/a.pdf", root + "/d.pdf"), QString());
        QCOMPARE(read(root + "/d.pdf"), "A");
        QCOMPARE(read(root + "/d-notes.md"), "notes of a");
        QCOMPARE(read(root + "/a-notes.md"), "missing");
        QCOMPARE(Files::move(root + "/d.pdf", root + "/D.pdf"), QString());
        QCOMPARE(read(root + "/D-notes.md"), "notes of a");
        QVERIFY(!Files::move(root + "/nothing.pdf", root + "/e.pdf").isEmpty());
    }

    void movesAreLoggedAndUndone() {
        QTemporaryDir dir;
        const QString root = dir.path();
        Library library(root + "/l.sqlite");
        QList<Move> moves;
        for (int i = 0; i < 150; ++i) {
            Paper next = paper(root + QStringLiteral("/%1.pdf").arg(i), QStringLiteral("T%1").arg(i));
            next.root = root;
            put(next.path, QByteArray::number(i));
            QVERIFY(!library.ensureDocument(next).isEmpty());
            QVERIFY(library.saveFacts(next));
            moves.append({next.path, root + QStringLiteral("/new-%1.pdf").arg(i)});
        }
        QVERIFY(library.changeTags(moves[3].from, {"kept"}, {}));
        put(moves[7].to, "in the way");
        QList<Move> done;
        QCOMPARE(library.moveFiles(moves, &done).size(), 1);
        QCOMPARE(done.size(), 149);
        QCOMPARE(library.papers().size(), 150);
        QCOMPARE(library.tagsByPath().value(moves[3].to), QStringList{"kept"});
        QCOMPARE(library.lastMoves().size(), 149);
        QVERIFY(library.moveFile(moves[3].from, moves[3].to));
        QCOMPARE(library.tagsByPath().value(moves[3].to), QStringList{"kept"});

        QList<Move> back;
        QCOMPARE(library.moveFiles(library.lastMoves(), &back, false), QStringList());
        QVERIFY(library.forgetLastMoves());
        QCOMPARE(library.lastMoves().size(), 0);
        for (int i = 0; i < 150; ++i)
            QCOMPARE(read(moves[i].from), QByteArray::number(i));
        QCOMPARE(read(moves[7].to), "in the way");
        QCOMPARE(library.tagsByPath().value(moves[3].from), QStringList{"kept"});
    }
};

QTEST_GUILESS_MAIN(NamingTests)
#include "naming_tests.moc"
