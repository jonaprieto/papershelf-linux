#include <QTemporaryDir>
#include <QTest>
#include <QUrlQuery>

#include "bibtex.h"
#include "lookup.h"
#include "records.h"

class CitationTests : public QObject {
    Q_OBJECT

    static Paper paper(const QString &path, const QString &title, const QString &author, int year) {
        Paper paper;
        paper.path = path;
        paper.title = title;
        paper.author = author;
        paper.year = year;
        return paper;
    }

    struct Registry {
        QHash<QString, Lookup::Reply> answers;
        QStringList asked;

        Lookup::Found find(const Lookup::Paper &paper) {
            Lookup lookup;
            lookup.setFetch([this](const QNetworkRequest &request, const std::function<void(const Lookup::Reply &)> &then) {
                const QString host = request.url().host();
                asked.append(request.url().toString());
                then(answers.value(host, {404, {}, 0}));
            });
            Lookup::Found out;
            lookup.ask(paper, [&](const Lookup::Found &found) { out = found; });
            [&] { QTRY_VERIFY_WITH_TIMEOUT(!lookup.running(), 5000); }();
            return out;
        }
    };

private slots:
    void namesAreSplitAndTurned() {
        QCOMPARE(Bibtex::people("Ada Moreau, Ivo Lindqvist"), (QStringList{"Ada Moreau", "Ivo Lindqvist"}));
        QCOMPARE(Bibtex::people("Ada Moreau, Ivo Lindqvist, and Sam Ortiz"), (QStringList{"Ada Moreau", "Ivo Lindqvist", "Sam Ortiz"}));
        QCOMPARE(Bibtex::people("Lamport, Leslie"), QStringList{"Lamport, Leslie"});
        QCOMPARE(Bibtex::people("Lamport, Leslie and Hoare, Tony"), (QStringList{"Lamport, Leslie", "Hoare, Tony"}));
        QCOMPARE(Bibtex::people("A. Moreau; I. Lindqvist"), (QStringList{"A. Moreau", "I. Lindqvist"}));
        QCOMPARE(Bibtex::people(""), QStringList());
        QCOMPARE(Bibtex::familyFirst("Edsger W. Dijkstra"), "Dijkstra, Edsger W.");
        QCOMPARE(Bibtex::familyFirst("Ludwig van der Rohe"), "van der Rohe, Ludwig");
        QCOMPARE(Bibtex::familyFirst("Plato"), "Plato");
        QCOMPARE(Bibtex::citationKey("Kurt Gödel", "1931", "«Über» formal"), QString("godel:1931:uber"));
        QCOMPARE(Bibtex::citationKey("", "", "..."), "entry");
    }

    void anEntryIsWrittenTheWayTheSettingsSay() {
        BibStyle style;
        const BibEntry entry = Bibtex::draft(paper("/s/a.pdf", "Sums & Products of 100% Sets", "Ada Moreau, Ivo Lindqvist", 1998), style);
        QCOMPARE(
            Bibtex::write(entry, style),
            "@article{moreau:1998:sums,\n  title  = {Sums \\& Products of 100\\% Sets},\n  author = {Moreau, Ada and Lindqvist, Ivo},\n  year   = {1998},\n}");
        style.align = style.trailingComma = false;
        style.quotes = style.sortFields = true;
        style.indent = 4;
        QCOMPARE(
            Bibtex::write(entry, style),
            "@article{moreau:1998:sums,\n    author = \"Moreau, Ada and Lindqvist, Ivo\",\n    title = \"Sums \\& Products of 100\\% Sets\",\n    year = \"1998\"\n}");
        BibEntry loud = entry;
        loud.fields = {{"title", "ON GÖDEL", false}, {"pages", "5-9", false}, {"month", "jul", true}};
        style.lowerCapitals = true;
        QCOMPARE(Bibtex::write(loud, style),
                 "@article{moreau:1998:sums,\n    month = jul,\n    pages = \"5--9\",\n    title = \"on gödel\"\n}");
    }

    void whatIsWrittenReadsBackTheSame() {
        for (const int width : {0, 30, 80})
            for (const bool quotes : {false, true}) {
                BibStyle style;
                style.lineWidth = width;
                style.quotes = quotes;
                BibEntry entry;
                entry.type = "inproceedings";
                entry.key = "a:2020:b";
                entry.set("title", "The {LaTeX} of \\{braces\\} and a \\\"{o} in a title that is long enough to wrap more than once");
                entry.set("author", "Müller, Jürgen and {The Very Long Consortium of Names}");
                entry.set("year", "2020");
                const auto read = Bibtex::parse(Bibtex::write(entry, style));
                QVERIFY(read);
                QCOMPARE(read->fields, entry.fields);
                QCOMPARE(Bibtex::write(*read, style), Bibtex::write(entry, style));
            }
    }

    void onlyWholeEntriesParse() {
        const auto entry =
            Bibtex::parse("% kept by hand\n@PhdThesis(knuth:63, Title = \"Finite {\"}Semifields\", month = jun # \"~3\", YEAR=1963)");
        QVERIFY(entry);
        QCOMPARE(entry->type, "thesis");
        QCOMPARE(entry->key, "knuth:63");
        QCOMPARE(entry->value("title"), "Finite {\"}Semifields");
        QCOMPARE(entry->value("year"), "1963");
        QVERIFY(Bibtex::parse("@misc{key,}"));
        for (const char *broken : {"", "@article", "@article{", "@article{a, title = {x}", "@article{a, title {x}}",
                                   "@article{a, title = {x}} and more", "@article{a, year = }", "not an entry"})
            QVERIFY2(!Bibtex::parse(broken), broken);
        QCOMPARE(Bibtex::extract("Here you go:\n```\n@book{a, title = {B {C}}}\n```"), "@book{a, title = {B {C}}}");
        QCOMPARE(Bibtex::extract("write to me@example"), QString());
    }

    void eachStandardWantsItsOwnFields() {
        BibEntry book{"book", "k", {{"title", "T", false}, {"editor", "E", false}, {"year", "2000", false}}};
        QCOMPARE(Bibtex::missing(book, "classic"), QStringList{"publisher"});
        QCOMPARE(Bibtex::missing(book, "biblatex"), QStringList{"author"});
        BibEntry online{"online", "k", {{"title", "T", false}}};
        QCOMPARE(Bibtex::missing(online, "biblatex"), (QStringList{"author or editor", "doi or eprint or url", "year"}));
        BibEntry dated{
            "article", "k", {{"title", "T", false}, {"author", "A", false}, {"journaltitle", "J", false}, {"date", "2020-01", false}}};
        QVERIFY(Bibtex::missing(dated, "biblatex").isEmpty());
        QVERIFY(Bibtex::missing({"dataset", "k", {}}, "biblatex").isEmpty());
    }

    void aBibliographyHasNoTwoEqualKeysAndKeepsWhatIsKept() {
        const QList<Paper> papers{paper("/s/b/1.pdf", "Order", "Ada Moreau", 1998), paper("/s/a/2.pdf", "Order again", "Ada Moreau", 1998),
                                  paper("/s/a/3.pdf", "Sets", "", 0), paper("/s/a/4.pdf", "Broken", "", 0)};
        const QHash<QString, KeptEntry> kept{{"/s/a/2.pdf", {"@misc{moreau:1998:order, title={Mine}}", "you", {}}},
                                             {"/s/a/4.pdf", {"@misc{oops", "you", {}}}};
        BibStyle style;
        auto list = Bibtex::bibliography(papers, kept, style);
        QStringList keys;
        for (const Citation &citation : list)
            keys.append(citation.key);
        QCOMPARE(keys, (QStringList{"", "moreau:1998:order", "moreau:1998:ordera", "sets"}));
        QCOMPARE(list[1].text, "@misc{moreau:1998:order, title={Mine}}");
        const QString file = Bibtex::document(list, style);
        QVERIFY(file.contains("% sets is missing author, journal, year required by biblatex\n@article{sets,"));
        QVERIFY(file.contains("% The entry for \"Broken\" does not read as BibTeX\n"));
        style.byFolder = style.completeOnly = true;
        list = Bibtex::bibliography(papers, kept, style);
        QCOMPARE(list.size(), 1);
        QVERIFY(!Bibtex::document(list, style).contains('%'));
    }

    void identifiersAreReadFromTheText() {
        QCOMPARE(Lookup::dois("see https://doi.org/10.1145/359545.359563. Also (doi:10.1016/S0021-9800(69)80032-3), 10.1145/359545.359563"),
                 (QStringList{"10.1145/359545.359563", "10.1016/S0021-9800(69)80032-3"}));
        QCOMPARE(Lookup::arxivId("arXiv:1706.03762v7 [cs.CL] 2 Aug 2023"), "1706.03762");
        QCOMPARE(Lookup::arxivId("arXiv:math.CO/0309136"), "math.CO/0309136");
        QCOMPARE(Lookup::isbns("ISBN 0-262-16209-1, tel 0-262-16209-2, ISBN-13: 978-0-262-16209-8"),
                 (QStringList{"0262162091", "9780262162098"}));
    }

    void aDoiIsTakenOnlyWhenItIsThisPapers() {
        Registry registry;
        registry.answers["doi.org"] = {200, records::clocks, 0};
        const auto found = registry.find(
            {"scan0001", "", "Time, Clocks, and the Ordering of\nEvents in a Distributed System\nLeslie Lamport\n10.1145/359545.359563"});
        QCOMPARE(found.source, "doi.org");
        QCOMPARE(found.entry.type, "article");
        QCOMPARE(found.entry.value("author"), "Lamport, Leslie");
        QCOMPARE(found.entry.value("journal"), "Communications of the ACM");
        QCOMPARE(found.entry.value("number"), "7");
        QCOMPARE(registry.asked.size(), 1);

        Registry other;
        other.answers["doi.org"] = {200, records::clocks, 0};
        const auto none = other.find({"Vector time", "Colin Fidge", "Vector time\nReferences\n[1] 10.1145/359545.359563"});
        QVERIFY(none.source.isEmpty() && none.error.isEmpty());
        QCOMPARE(other.asked.size(), 2);
        QVERIFY(other.asked[1].contains("api.crossref.org"));
        for (const QString &address : std::as_const(other.asked))
            QVERIFY2(!address.contains("mailto") && !address.contains('@'), qPrintable(address));
    }

    void aTitleSearchPicksTheSameTitle() {
        Registry registry;
        registry.answers["api.crossref.org"] = {200, records::titleSearch, 0};
        const auto found =
            registry.find({"Language Primitives and Type Discipline for Structured Communication-Based Programming", "Kohei Honda", ""});
        QCOMPARE(found.entry.value("doi"), "10.1007/bfb0053567");
        QCOMPARE(found.entry.type, "inproceedings");
        QCOMPARE(found.entry.value("booktitle"), "Programming Languages and Systems");
        QCOMPARE(found.entry.value("author"), "Honda, Kohei and {The Group}");
        QVERIFY(QUrlQuery(QUrl(registry.asked[0]))
                    .queryItemValue("query.bibliographic", QUrl::FullyDecoded)
                    .endsWith("Programming Kohei Honda"));
    }

    void arxivAndBooksAreRead() {
        const auto preprint = Lookup::readArxiv(records::preprintFeed);
        QCOMPARE(preprint.size(), 1);
        QCOMPARE(preprint[0].value("title"), "Attention Is All You Need");
        QCOMPARE(preprint[0].value("eprint"), "1706.03762");
        QCOMPARE(preprint[0].value("author"), "Vaswani, Ashish and Shazeer, Noam");
        QVERIFY(Bibtex::missing(preprint[0], "biblatex").isEmpty());
        QVERIFY(Lookup::readArxiv("<feed><entry>").isEmpty());
        const auto book = Lookup::readBook(records::bookRecord);
        QCOMPARE(book[0].value("year"), "2002");
        QCOMPARE(book[0].value("isbn"), "0262162091");
        QVERIFY(Lookup::readBook("[]").isEmpty());
        QVERIFY(Lookup::readSearch("<html>").isEmpty());
    }

    void aBusyOrMissingRegistryIsSaid() {
        Registry busy;
        busy.answers["api.crossref.org"] = {429, {}, 1};
        QVERIFY(busy.find({"Order", "", ""}).error.contains("busy"));
        QCOMPARE(busy.asked.size(), 2);
        Registry offline;
        offline.answers["api.crossref.org"] = {0, {}, 0};
        QVERIFY(offline.find({"Order", "", ""}).error.contains("reached"));
    }

    void aFoundRecordIsMergedAndSaysWhatChanged() {
        const BibEntry base = Bibtex::draft(paper("/s/a.pdf", "Time Clocks", "Leslie Lamport", 1978), {});
        const BibEntry found = Lookup::readDoi(records::clocks)[0];
        QStringList changed;
        const BibEntry merged = Lookup::merge(base, found, false, &changed);
        QCOMPARE(merged.key, "lamport:1978:time");
        QCOMPARE(changed, (QStringList{"title", "journal", "volume", "number", "pages", "doi"}));
        QVERIFY(Bibtex::missing(merged, "biblatex").isEmpty());
        BibEntry vague = found;
        vague.type = "misc";
        QCOMPARE(Lookup::merge(base, vague, true, &changed).type, "article");
    }
};

QTEST_GUILESS_MAIN(CitationTests)
#include "citation_tests.moc"
