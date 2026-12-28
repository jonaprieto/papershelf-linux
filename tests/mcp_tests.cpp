#include <QtTest>

#include "backend.h"
#include "highlighters.h"
#include "library.h"
#include "mcp.h"
#include "samples.h"
#include "scanner.h"

namespace {

struct Shelfful {
    QTemporaryDir dir;
    Places places{dir.filePath("data"), dir.filePath("config"), dir.filePath("cache"), {}};
    std::unique_ptr<McpServer> server = std::make_unique<McpServer>(places);
    int serial = 0;

    QString at(const QString &name) const { return dir.filePath("shelf/" + name); }

    Shelfful() {
        QDir().mkpath(at("logic"));
        writeSample(at("logic/order.pdf"), {"Order Theory",
                                            "Ada Birkhoff",
                                            {{"A lattice has meets", "and joins, as the ortho-", "gonal case shows"},
                                             {"Every filter is proper", "but not every filter is prime"},
                                             {"Nothing about zebras"}}});
        writeSample(at("sets.pdf"), {"Naive Sets", "Paul H", {{"Sets have elements"}, {"The zebra axiom of choice"}}});
        index();
    }

    void index() const {
        Library library(places.data + "/library.sqlite");
        for (const QString name : {"logic/order.pdf", "sets.pdf"}) {
            std::atomic<bool> stop = false;
            for (const FoundFile &file : walkSources({dir.filePath("shelf")}, false, stop).files) {
                if (file.path != at(name))
                    continue;
                Paper paper = Indexer::readPaper(file, {});
                paper.documentId = library.ensureDocument(paper);
                QVERIFY(library.saveFacts(paper));
                QVERIFY(library.saveText(paper.documentId, Indexer::readText(file.path, {})));
            }
        }
    }

    QJsonObject ask(const QString &method, const QJsonObject &params = {}) {
        return QJsonDocument::fromJson(
                   server->respond(QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", ++serial}, {"method", method}, {"params", params}})
                                       .toJson(QJsonDocument::Compact)))
            .object();
    }
    const QJsonObject call(const QString &tool, const QJsonObject &arguments = {}) {
        const QJsonObject result = ask("tools/call", {{"name", tool}, {"arguments", arguments}})["result"].toObject();
        return result["isError"].toBool() ? QJsonObject{{"error", said(result)}}
                                          : with(result["structuredContent"].toObject(), said(result));
    }
    static QString said(const QJsonObject &result) { return result["content"].toArray()[0].toObject()["text"].toString(); }
    static QJsonObject with(QJsonObject data, const QString &text) {
        data["said"] = text;
        return data;
    }
};

} // namespace

class McpTests : public QObject {
    Q_OBJECT

private slots:
    void filesAreRenamedOnlyAsProposed() {
        Shelfful shelf;
        const QJsonObject plan = shelf.call("propose_file_changes", {{"pattern", "[author:surname]-[title]"}});
        QCOMPARE(plan["changes"].toArray().size(), 2);
        QCOMPARE(plan["changes"][0]["to"].toString(), shelf.at("logic/birkhoff-order-theory.pdf"));
        QVERIFY(!plan["allowed"].toBool());
        QVERIFY(shelf.call("apply_file_changes", {{"token", plan["token"]}})["error"].toString().contains("not let agents"));
        QVERIFY(QFile::exists(shelf.at("logic/order.pdf")));

        {
            Settings settings(shelf.places.config + "/settings.json");
            settings.set("agentsRename", true);
        }
        QVERIFY(shelf.call("apply_file_changes", {{"token", "../../config/settings"}})["error"].toString().contains("no such proposal"));
        QVERIFY(shelf.call("propose_file_changes", {{"pattern", "[titel]"}})["error"].toString().contains("[titel]"));
        QVERIFY(shelf
                    .call("propose_file_changes",
                          {{"names", QJsonArray{QJsonObject{{"document", "Naive Sets"}, {"name", "../logic/order"}}}}})["changes"][0]["to"]
                    .toString()
                    .endsWith("shelf/logic-order.pdf"));
        const QString outside = shelf.dir.filePath("outside.pdf");
        QVERIFY(writeSample(outside, {"X", "Y", {{"z"}}}));
        QVERIFY(shelf.call("propose_file_changes", {{"names", QJsonArray{QJsonObject{{"document", outside}, {"name", "a"}}}}})["error"]
                    .toString()
                    .contains("not in the library"));

        QFile changed(shelf.at("sets.pdf"));
        QVERIFY(changed.open(QIODevice::Append));
        changed.write("\n");
        changed.close();
        QVERIFY(shelf.call("apply_file_changes", {{"token", plan["token"]}})["error"].toString().contains("changed since"));
        QVERIFY(QFile::exists(shelf.at("logic/order.pdf")));

        const QJsonObject again =
            shelf.call("propose_file_changes", {{"folder", shelf.at("logic")}, {"pattern", "[author:surname]-[title]"}});
        QCOMPARE(shelf.call("apply_file_changes", {{"token", again["token"]}})["renamed"].toArray().size(), 1);
        QVERIFY(QFile::exists(shelf.at("logic/birkhoff-order-theory.pdf")));
        QVERIFY(shelf.call("apply_file_changes", {{"token", again["token"]}}).contains("error"));
        QCOMPARE(shelf.call("read_document", {{"document_id", "Order Theory"}}).contains("error"), false);
        Library library(shelf.places.data + "/library.sqlite");
        QCOMPARE(library.lastMoves().size(), 1);
    }

    void copiesAreReported() {
        Shelfful shelf;
        QVERIFY(shelf.call("find_duplicates")["groups"].toArray().isEmpty());
        const QString copy = shelf.at("logic/sets copy.pdf");
        QVERIFY(QFile::copy(shelf.at("sets.pdf"), copy));
        Library library(shelf.places.data + "/library.sqlite");
        std::atomic<bool> stop = false;
        for (const FoundFile &file : walkSources({shelf.dir.filePath("shelf")}, false, stop).files) {
            if (file.path != copy)
                continue;
            Paper paper = Indexer::readPaper(file, {});
            library.ensureDocument(paper);
            QVERIFY(library.saveFacts(paper));
        }
        const QJsonArray groups = shelf.call("find_duplicates")["groups"].toArray();
        QCOMPARE(groups.size(), 1);
        QCOMPARE(groups[0]["kind"].toString(), "identical");
        QCOMPARE(groups[0]["documents"].toArray().size(), 2);
        QVERIFY(shelf.call("find_duplicates", {{"folder", shelf.at("logic")}})["groups"].toArray().isEmpty());
    }

    void bothHandshakesAreAnswered() {
        Shelfful shelf;
        const QJsonObject old =
            shelf.ask("initialize", {{"protocolVersion", "2025-03-26"}, {"clientInfo", QJsonObject{{"name", "codex"}}}})["result"]
                .toObject();
        QCOMPARE(old["protocolVersion"].toString(), "2025-03-26");
        QCOMPARE(old["serverInfo"].toObject()["name"].toString(), "papershelf");
        QVERIFY(shelf.server->respond(R"({"jsonrpc":"2.0","method":"notifications/initialized"})").isEmpty());
        QVERIFY(shelf.ask("server/discover")["result"].toObject()["supportedVersions"].toArray().contains("2026-07-28"));
        QCOMPARE(shelf.ask("tools/list", {{"_meta", QJsonObject{{"io.modelcontextprotocol/protocolVersion", "1999-01-01"}}}})["error"]
                     .toObject()["code"]
                     .toInt(),
                 -32022);
        QCOMPARE(shelf.ask("nonsense")["error"].toObject()["code"].toInt(), -32601);
        QCOMPARE(shelf.ask("tools/call", {{"name", "nonsense"}})["error"].toObject()["code"].toInt(), -32602);
        QCOMPARE(QJsonDocument::fromJson(shelf.server->respond("{broken"))["error"]["code"].toInt(), -32700);
        const QJsonArray tools = shelf.ask("tools/list")["result"].toObject()["tools"].toArray();
        QCOMPARE(tools.size(), 23);
        for (const QJsonValue &tool : tools) {
            QCOMPARE(tool["inputSchema"]["type"].toString(), "object");
            for (const QJsonValue &name : tool["inputSchema"]["required"].toArray())
                QVERIFY2(tool["inputSchema"]["properties"].toObject().contains(name.toString()), qPrintable(tool["name"].toString()));
        }
    }

    void theLibraryIsListedSearchedAndRead() {
        Shelfful shelf;
        const QJsonObject all = shelf.call("list_documents");
        QCOMPARE(all["matched"].toInt(), 2);
        QCOMPARE(shelf.call("list_documents", {{"query", "author:birkhoff pages:>2"}})["documents"][0]["title"].toString(), "Order Theory");
        QCOMPARE(shelf.call("list_documents", {{"folder", shelf.at("logic")}})["matched"].toInt(), 1);
        const QJsonObject first = shelf.call("list_documents", {{"limit", 1}});
        QCOMPARE(first["next_cursor"].toString(), "1");
        QVERIFY(shelf.call("list_documents", {{"limit", 1}, {"cursor", "1"}})["documents"][0]["path"] != first["documents"][0]["path"]);

        const QJsonObject zebra = shelf.call("search_documents", {{"query", "\"zebra axiom\""}});
        QCOMPARE(zebra["matched"].toInt(), 1);
        QCOMPARE(zebra["documents"][0]["page"].toInt(), 2);
        QVERIFY(zebra["documents"][0]["excerpt"].toString().contains("zebra axiom of choice"));
        QCOMPARE(shelf.call("search_documents", {{"query", "zebra author:birkhoff"}})["documents"][0]["title"].toString(), "Order Theory");
        QVERIFY(shelf.call("search_documents", {{"query", "author:birkhoff"}}).contains("error"));

        const QString id = zebra["documents"][0]["document_id"].toString();
        QVERIFY(shelf.call("read_document", {{"document_id", id}})["said"].toString().contains("## Page 2"));
        QCOMPARE(shelf.call("read_page", {{"document_id", "naive sets"}, {"page", 1}})["said"].toString(), "Sets have elements");
        QVERIFY(!shelf.call("read_document", {{"document_id", id}, {"pages", "2"}})["said"].toString().contains("elements"));
        QVERIFY(shelf.call("read_page", {{"document_id", id}, {"page", 9}})["error"].toString().contains("2 pages"));
        QVERIFY(shelf.call("read_document", {{"document_id", id}, {"pages", "3-1"}}).contains("error"));
        QVERIFY(shelf.call("read_page", {{"document_id", "no such"}, {"page", 1}}).contains("error"));
        QVERIFY(shelf.call("read_document", {{"path", "/nowhere.pdf"}}).contains("error"));
    }

    void papersAreTaggedTogether() {
        Shelfful shelf;
        QCOMPARE(shelf.call("list_tags")["tags"].toArray().size(), 0);
        const QJsonArray both{shelf.at("sets.pdf"), "Order Theory"};
        QCOMPARE(shelf.call("set_tags", {{"documents", both}, {"add", QJsonArray{"logic", "to read"}}})["added"].toInt(), 4);
        const QJsonObject again = shelf.call(
            "set_tags", {{"documents", QJsonArray{"Order Theory"}}, {"add", QJsonArray{"LOGIC"}}, {"remove", QJsonArray{"to read"}}});
        QCOMPARE(again["added"].toInt(), 0);
        QCOMPARE(again["removed"].toInt(), 1);
        QCOMPARE(shelf.call("list_tags")["tags"][0]["documents"].toInt(), 2);
        const QJsonObject reading = shelf.call("list_documents", {{"query", "tag:\"to read\""}});
        QCOMPARE(reading["matched"].toInt(), 1);
        QCOMPARE(reading["documents"][0]["tags"].toArray(), (QJsonArray{"logic", "to read"}));
        QVERIFY(shelf.call("set_tags", {{"documents", QJsonArray{"no such", "Order Theory"}}, {"add", QJsonArray{"x"}}}).contains("error"));
        QCOMPARE(shelf.call("list_tags")["tags"].toArray().size(), 2);
    }

    void aBibliographyIsMadeAndCorrected() {
        Shelfful shelf;
        const QJsonObject all = shelf.call("bibliography", {{"query", "author:birkhoff"}});
        QCOMPARE(all["count"].toInt(), 1);
        QCOMPARE(all["incomplete"].toInt(), 1);
        const QString key = all["citations"][0]["key"].toString();
        QVERIFY(all["said"].toString().contains("@article{" + key + ','));
        const QString entry = "@book{" + key + ", title={Order Theory}, author={Birkhoff, Ada}, year={1940}}";
        const QJsonObject kept = shelf.call("set_citation", {{"document_id", "Order Theory"}, {"bibtex", entry}});
        QVERIFY2(!kept.contains("error"), qPrintable(kept["error"].toString()));
        QCOMPARE(kept["missing"].toArray(), QJsonArray());
        const QJsonObject named = shelf.call("bibliography", {{"documents", QJsonArray{"Order Theory"}}, {"standard", "classic"}});
        QCOMPARE(named["citations"][0]["kept"].toBool(), true);
        QCOMPARE(named["citations"][0]["missing"].toArray(), QJsonArray{"publisher"});
        QVERIFY(shelf.call("set_citation", {{"document_id", "Order Theory"}, {"bibtex", "@book{broken"}}).contains("error"));
        QVERIFY(shelf.call("bibliography", {{"standard", "apa"}}).contains("error"));
        QVERIFY(shelf.call("bibliography", {{"query", "author:nobody"}}).contains("error"));
        QVERIFY(shelf.call("bibliography", {{"documents", QJsonArray{"Order Theory"}}, {"query", "x"}}).contains("error"));
    }

    void aPaperChangedSinceItWasReadIsReadAgain() {
        Shelfful shelf;
        QTest::qWait(20);
        writeSample(shelf.at("sets.pdf"), {"Naive Sets", "Paul H", {{"Rewritten this morning"}}});
        QCOMPARE(shelf.call("read_page", {{"path", shelf.at("sets.pdf")}, {"page", 1}})["said"].toString(), "Rewritten this morning");
    }

    void marksAndNotesAreWrittenIntoThePdf() {
        Shelfful shelf;
        shelf.ask("initialize", {{"protocolVersion", "2025-06-18"}, {"clientInfo", QJsonObject{{"name", "codex"}, {"title", "Codex"}}}});
        const QString path = shelf.at("logic/order.pdf");
        const QJsonObject empty = shelf.call("list_highlights", {{"path", path}});
        QCOMPARE(empty["count"].toInt(), 0);

        const QJsonObject added =
            shelf.call("add_highlight", {{"path", path}, {"page", 1}, {"text", "Joins, as the orthogonal  case"}, {"note", "Check this"}});
        QVERIFY2(!added.contains("error"), qPrintable(added["error"].toString()));
        const QString id = added["mark"]["id"].toString();
        QCOMPARE(added["mark"]["author"].toString(), "Codex");
        QCOMPARE(added["mark"]["note"].toString(), "Check this");
        QVERIFY(added["mark"]["quoted"].toString().contains("joins"));
        QVERIFY(QFile::exists(shelf.at("logic/order-notes.md")));

        QVERIFY(shelf.call("add_highlight", {{"path", path}, {"page", 2}, {"text", "filter is"}})["error"].toString().contains("2 times"));
        QVERIFY(
            shelf.call("add_highlight", {{"path", path}, {"page", 2}, {"text", "not here"}})["error"].toString().contains("not on page 2"));
        QVERIFY(shelf.call("add_highlight", {{"path", path}, {"page", 7}, {"text", "x"}})["error"].toString().contains("3 pages"));

        const QJsonArray styles = shelf.call("get_highlight_profile")["styles"].toArray();
        const QJsonObject changed = shelf.call("update_highlight", {{"path", path},
                                                                    {"id", '#' + added["mark"]["short_id"].toString()},
                                                                    {"reply", "It holds"},
                                                                    {"author", "Bo"},
                                                                    {"style_id", styles[2]["style_id"]}});
        QCOMPARE(changed["mark"]["id"].toString(), id);
        QCOMPARE(changed["mark"]["note"].toString(), "Check this");
        QCOMPARE(changed["mark"]["replies"][0]["author"].toString(), "Bo");
        QCOMPARE(changed["mark"]["meaning"].toString(), styles[2]["meaning"].toString());
        QCOMPARE(shelf.call("update_highlight", {{"path", path}, {"id", id}, {"note", "Checked"}})["mark"]["replies"].toArray().size(), 1);

        const QJsonObject now = shelf.call("list_highlights", {{"path", path}});
        QCOMPARE(now["count"].toInt(), 1);
        QVERIFY(now["revision"] != empty["revision"]);
        QCOMPARE(shelf.call("list_highlights", {{"path", path}, {"since_revision", now["revision"]}})["changed"].toBool(), false);
        QVERIFY(shelf.call("export_notes", {{"path", path}})["said"].toString().contains("Checked"));

        QCOMPARE(
            shelf
                .call("add_highlight",
                      {{"path", path}, {"page", 3}, {"text", "about zebras"}, {"kind", "underline"}, {"color", "#112233"}})["mark"]["kind"]
                .toString(),
            "underline");
        QVERIFY(!shelf.call("remove_highlight", {{"path", path}, {"id", id}}).contains("error"));
        QCOMPARE(shelf.call("list_highlights", {{"path", path}})["count"].toInt(), 1);
        QVERIFY(shelf.call("remove_highlight", {{"path", path}, {"id", id}}).contains("error"));
    }

    void coloursAndBookmarksReachAnOpenWindow() {
        Shelfful shelf;
        const QString path = shelf.at("sets.pdf");
        Backend window(shelf.places);
        QVERIFY(window.listen(shelf.places.instance()));
        window.start();
        window.tabs()->open(path);
        QTRY_VERIFY(window.tabs()->current() && window.tabs()->current()->ready());
        QSignalSpy raised(&window, &Backend::raiseWanted);

        QVERIFY(!shelf.call("add_bookmark", {{"path", path}, {"page", 2}, {"label", "Choice"}}).contains("error"));
        QTRY_COMPARE(window.bookmarks()->all().size(), 1);
        const QJsonValue id = shelf.call("list_bookmarks", {{"path", path}})["bookmarks"][0]["id"];
        QVERIFY(shelf.call("rename_bookmark", {{"path", shelf.at("logic/order.pdf")}, {"id", id}, {"label", "No"}}).contains("error"));
        QVERIFY(!shelf.call("rename_bookmark", {{"path", path}, {"id", id}, {"label", "The axiom"}}).contains("error"));
        QTRY_COMPARE(window.bookmarks()->all().value(0).toMap()["label"].toString(), "The axiom");
        QVERIFY(!shelf.call("remove_bookmark", {{"path", path}, {"id", id}}).contains("error"));
        QTRY_COMPARE(window.bookmarks()->all().size(), 0);

        const int before = int(window.tabs()->current()->styles().size());
        const QString style = shelf.call("add_highlighter", {{"color", "#9b59b6"}, {"meaning", "To cite"}})["style"]["style_id"].toString();
        QTRY_COMPARE(window.tabs()->current()->styles().size(), before + 1);
        QVERIFY(!shelf.call("set_highlight_profile", {{"path", path}, {"style_id", style}, {"meaning", "Quoted"}}).contains("error"));
        QTRY_COMPARE(window.tabs()->current()->styles().last().toMap()["meaning"].toString(), "Quoted");
        QCOMPARE(shelf.call("get_highlight_profile")["styles"].toArray().last()["meaning"].toString(), "To cite");
        QVERIFY(!shelf.call("set_highlight_profile", {{"path", path}, {"style_id", style}, {"reset", true}}).contains("error"));
        QTRY_COMPARE(window.tabs()->current()->styles().last().toMap()["meaning"].toString(), "To cite");
        QVERIFY(shelf.call("set_highlight_profile", {{"style_id", style}, {"color", "red"}}).contains("error"));

        QVERIFY(!shelf.call("add_highlight", {{"path", path}, {"page", 1}, {"text", "Sets have"}}).contains("error"));
        QTRY_COMPARE_WITH_TIMEOUT(window.tabs()->current()->marks().size(), 1, 8000);
        QCOMPARE(raised.count(), 0);
    }

    void agentsStayOutWhenAiIsOff() {
        Shelfful shelf;
        QDir().mkpath(shelf.places.config);
        QFile settings(shelf.places.config + "/settings.json");
        QVERIFY(settings.open(QIODevice::WriteOnly));
        settings.write(R"({"aiEnabled": false})");
        settings.close();
        QVERIFY(shelf.call("list_documents")["error"].toString().contains("turned off"));
    }

    void theProgramSpeaksOverItsPipes() {
        Shelfful shelf;
        QProcess program;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        for (const auto &[name, folder] : {std::pair{"XDG_DATA_HOME", "data"}, {"XDG_CONFIG_HOME", "config"}, {"XDG_CACHE_HOME", "cache"}})
            environment.insert(name, shelf.dir.filePath("home/" + QString(folder)));
        for (const QString name : {"WAYLAND_DISPLAY", "DISPLAY", "QT_QPA_PLATFORM"})
            environment.remove(name);
        QVERIFY(QDir().mkpath(shelf.dir.filePath("home/data")));
        QVERIFY(QFile::rename(shelf.places.data, shelf.dir.filePath("home/data/papershelf")));
        program.setProcessEnvironment(environment);
        program.start(QCoreApplication::applicationDirPath() + "/papershelf", {"mcp"});
        program.write(
            "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2025-06-18\"}}\n"
            "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}\n"
            "{\"jsonrpc\":\"2.0\",\"id\":\"two\",\"method\":\"tools/call\",\"params\":{\"name\":\"search_documents\",\"arguments\":{\"query\":\"zebra\"}}}\n");
        program.closeWriteChannel();
        QVERIFY(program.waitForFinished(15000));
        QCOMPARE(program.exitCode(), 0);
        const QList<QByteArray> lines = program.readAllStandardOutput().trimmed().split('\n');
        QCOMPARE(lines.size(), 2);
        QCOMPARE(QJsonDocument::fromJson(lines[1])["id"].toString(), "two");
        QCOMPARE(QJsonDocument::fromJson(lines[1])["result"]["structuredContent"]["matched"].toInt(), 2);
    }
};

QTEST_MAIN(McpTests)
#include "mcp_tests.moc"
