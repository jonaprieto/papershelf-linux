#include <QtTest>

#include <QClipboard>
#include <QPainter>
#include <QPdfWriter>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>

#include "backend.h"
#include "images.h"
#include "samples.h"
#include "theme.h"
#include "translator.h"

namespace {

QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

struct App {
    QTemporaryDir dir;
    std::unique_ptr<Theme> theme;
    std::unique_ptr<Translator> translator;
    std::unique_ptr<Backend> backend;
    std::unique_ptr<QQmlApplicationEngine> engine;
    QQuickWindow *window = nullptr;
    QStringList warnings;

    QString shelf(const QString &name) const { return dir.filePath("shelf/" + name); }

    void papers() const {
        QDir().mkpath(shelf("logic"));
        QStringList lines;
        for (int i = 1; i <= 40; ++i)
            lines.append(QStringLiteral("Line %1 of the proof about lattices").arg(i));
        writeSample(shelf("logic/order.pdf"),
                    {"Order Theory", "Ada Birkhoff", {lines, {"Second page speaks of filters"}, {"Third page"}, {"Fourth page"}}});
        writeSample(shelf("sets.pdf"), {"Naive Sets", "Paul H", {{"Sets have elements"}, {"The zebra axiom"}}});
        writeSample(shelf("types.pdf"), {"Type Systems", "Per M", {{"Types have terms"}}});
    }

    void start(const QByteArray &language = "en") {
        write(dir.filePath("language"), language);
        const Places places{dir.filePath("data"), dir.filePath("config"), dir.filePath("cache"), {}};
        theme = std::make_unique<Theme>(dir.path(), nullptr, "false", dir.filePath("events"));
        translator = std::make_unique<Translator>(dir.filePath("language"), ":/i18n");
        QCoreApplication::installTranslator(translator.get());
        backend = std::make_unique<Backend>(places);
        engine = std::make_unique<QQmlApplicationEngine>();
        QObject::connect(engine.get(), &QQmlEngine::warnings, [this](const QList<QQmlError> &found) {
            for (const QQmlError &warning : found)
                warnings.append(warning.toString());
        });
        engine->addImageProvider("page", new PageImages(2));
        engine->addImageProvider("cover", new CoverImages(places.cache + "/covers"));
        engine->rootContext()->setContextProperty("theme", theme.get());
        engine->rootContext()->setContextProperty("translator", translator.get());
        engine->rootContext()->setContextProperty("backend", backend.get());
        engine->load(QUrl("qrc:/Main.qml"));
        QVERIFY2(!engine->rootObjects().isEmpty(), qPrintable(warnings.join('\n')));
        window = qobject_cast<QQuickWindow *>(engine->rootObjects().first());
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        backend->start();
    }

    ~App() {
        engine.reset();
        backend.reset();
        if (translator)
            QCoreApplication::removeTranslator(translator.get());
    }

    QQuickItem *at(const QString &name) const { return item(window->contentItem(), name); }
    QObject *popup(const QString &name) const { return window->findChild<QObject *>(name); }
    bool shown(const QString &name) const { return popup(name)->property("opened").toBool(); }
    void press(int key, Qt::KeyboardModifiers modifiers = {}) const { QTest::keyClick(window, Qt::Key(key), modifiers); }
    void press(char key) const { QTest::keyClick(window, key); }
    void type(const QString &text) const {
        for (const QChar c : text)
            QTest::keyClick(window, c.toLatin1());
    }
    void click(const QString &name) const {
        QPoint last(-1, -1);
        int still = 0;
        const bool settled = QTest::qWaitFor([&] {
            QTest::qWait(25);
            const auto *target = at(name);
            const QPoint now =
                target && target->isVisible() ? target->mapToScene({target->width() / 2, target->height() / 2}).toPoint() : QPoint(-1, -1);
            still = now == last && now != QPoint(-1, -1) ? still + 1 : 0;
            last = now;
            return still > 4;
        });
        QVERIFY2(settled, qPrintable(name));
        QTest::mouseClick(window, Qt::LeftButton, {}, last);
    }
    bool shelved(int papers = 3) const {
        backend->addSources({dir.filePath("shelf")});
        return QTest::qWaitFor([&] { return backend->shelf()->count() == papers && backend->stage().isEmpty(); });
    }
    bool open(const QString &name) const {
        backend->tabs()->open(shelf(name));
        return QTest::qWaitFor([&] { return backend->tabs()->current() && backend->tabs()->current()->ready(); });
    }
    bool drawn(const QString &name) const {
        const QString file = "%2F" + QUrl::toPercentEncoding(name);
        const std::function<bool(const QQuickItem *)> shows = [&](const QQuickItem *from) {
            const QString source = from->property("source").toString();
            return (source.startsWith("image://page/") && source.endsWith(file) && from->property("status").toInt() == 1) ||
                   std::ranges::any_of(from->childItems(), shows);
        };
        return QTest::qWaitFor([&] { return shows(window->contentItem()); });
    }
    QString reading() const {
        return backend->tabs()->current() ? QFileInfo(backend->tabs()->current()->path()).completeBaseName() : QString();
    }
    QPoint onPage(int page, QPointF at) const {
        auto *flick = item(this->at(backend->tabs()->pane() == 1 ? "view1" : "view0"), "pages");
        auto *pane = flick->parentItem();
        while (pane && !pane->property("ratio").isValid())
            pane = pane->parentItem();
        const double ratio = pane->property("ratio").toDouble();
        const double gap = pane->property("gap").toDouble();
        auto *document = backend->tabs()->current();
        const double left = (flick->property("contentWidth").toDouble() - document->pageSize(page).width() * ratio) / 2;
        const QPointF inside(left + at.x() * ratio - flick->property("contentX").toDouble(),
                             document->pageTop(page, ratio, gap) + at.y() * ratio - flick->property("contentY").toDouble());
        return flick->mapToScene(inside).toPoint();
    }
    bool drag(const QString &words, int page = 0) const {
        PdfFile file;
        file.open(backend->tabs()->current()->path());
        const PageText text = file.text(page);
        const auto found = text.find(words);
        if (found.isEmpty() || !QTest::qWaitFor([&] { return !backend->tabs()->current()->textOf(page).isEmpty(); }))
            return false;
        const QRectF first = text.boxes[found[0].first];
        const QRectF last = text.boxes[found[0].second];
        const QPoint from = onPage(page, {first.left() + 0.5, first.center().y()});
        const QPoint to = onPage(page, {last.right() - 0.5, last.center().y()});
        QTest::mousePress(window, Qt::LeftButton, {}, from);
        QTest::mouseMove(window, (from + to) / 2);
        QTest::mouseMove(window, to);
        QTest::mouseRelease(window, Qt::LeftButton, {}, to);
        return backend->tabs()->current()->selectedText() == words;
    }
    QList<Mark> saved(const QString &name) const {
        PdfFile file;
        file.open(shelf(name));
        return file.marks();
    }
};

} // namespace

class WindowTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        qputenv("LC_ALL", "C.UTF-8");
        QQuickStyle::setStyle("Material");
    }

    void anEmptyLibrarySaysWhatToDo() {
        App app;
        app.start();
        QTRY_VERIFY(app.at("empty")->isVisible());
        QCOMPARE(app.warnings, QStringList());
    }

    void theLibraryIsSearchedAndOpenedFromTheKeyboard() {
        App app;
        app.papers();
        app.start();
        QVERIFY(app.shelved());
        QVERIFY(!app.at("empty")->isVisible());
        app.press(Qt::Key_2, Qt::ControlModifier);
        QTRY_COMPARE(app.at("list")->property("count").toInt(), 3);
        QTRY_COMPARE(app.backend->textCount(), 3);
        app.press('/');
        QTRY_VERIFY(app.at("search")->hasActiveFocus());
        app.type("zebra");
        QTRY_COMPARE(app.backend->shelf()->count(), 1);
        app.press(Qt::Key_Return);
        QTRY_VERIFY(app.backend->tabs()->current() && app.backend->tabs()->current()->ready());
        QCOMPARE(app.backend->tabs()->current()->path(), app.shelf("sets.pdf"));
        QTRY_COMPARE(app.backend->tabs()->current()->page(), 1);
        app.press(Qt::Key_Escape);
        QTRY_COMPARE(app.backend->tabs()->currentIndex(), -1);
        QCOMPARE(app.warnings, QStringList());
    }

    void aDraggedPassageIsMarkedNotedAndUndone() {
        App app;
        app.papers();
        app.start();
        QVERIFY(app.open("logic/order.pdf"));
        QVERIFY(app.drag("proof about"));
        QTRY_VERIFY(app.at("markBar")->isVisible());
        app.press('2');
        QTRY_COMPARE(app.saved("logic/order.pdf").size(), 1);
        QTRY_COMPARE(app.backend->tabs()->current()->marks().size(), 1);
        QCOMPARE(app.saved("logic/order.pdf")[0].colour.name().toUpper(),
                 app.backend->tabs()->current()->styles()[1].toMap()["colour"].value<QColor>().name().toUpper());

        app.press('n');
        QTRY_VERIFY(app.at("noteBox") && app.at("noteBox")->hasActiveFocus());
        app.type("Why 3 here?");
        QCOMPARE(app.backend->tabs()->current()->marks().size(), 1);
        app.press(Qt::Key_Return, Qt::ControlModifier);
        QTRY_COMPARE(app.saved("logic/order.pdf")[0].note, "Why 3 here?");
        QTRY_VERIFY(!app.at("noteBox"));

        app.press('4');
        QTRY_COMPARE(app.saved("logic/order.pdf")[0].colour.name().toUpper(),
                     app.backend->tabs()->current()->styles()[3].toMap()["colour"].value<QColor>().name().toUpper());
        QTRY_VERIFY(!app.backend->tabs()->current()->saving());
        app.press(Qt::Key_Z, Qt::ControlModifier);
        app.press(Qt::Key_Z, Qt::ControlModifier);
        app.press(Qt::Key_Z, Qt::ControlModifier);
        QTRY_COMPARE(app.saved("logic/order.pdf").size(), 0);
        app.press(Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(app.saved("logic/order.pdf").size(), 1);
        QCOMPARE(app.warnings, QStringList());
    }

    void aNoteIsWrittenStraightFromASelection() {
        App app;
        app.papers();
        app.start();
        QVERIFY(app.open("sets.pdf"));
        QVERIFY(app.drag("have elements"));
        app.press('n');
        QTRY_VERIFY(app.at("noteBox") && app.at("noteBox")->hasActiveFocus());
        app.type("Extension");
        app.press(Qt::Key_Escape);
        QTRY_COMPARE(app.saved("sets.pdf").value(0).note, "Extension");
        QCOMPARE(app.warnings, QStringList());
    }

    void theArmedHighlighterMarksEverySelection() {
        App app;
        app.papers();
        app.start();
        QVERIFY(app.open("sets.pdf"));
        app.press('m');
        app.drag("Sets");
        QTRY_COMPARE(app.saved("sets.pdf").size(), 1);
        app.press(Qt::Key_Escape);
        app.press(Qt::Key_Escape);
        QVERIFY(app.backend->tabs()->current());
        QCOMPARE(app.warnings, QStringList());
    }

    void coloursAndMeaningsAreEditedInTheWindow() {
        App app;
        app.papers();
        app.start();
        QVERIFY(app.open("sets.pdf"));
        app.press(Qt::Key_Comma, Qt::ControlModifier);
        QTRY_VERIFY(app.shown("settings"));
        app.click("pane-highlighters");
        QTRY_VERIFY(app.at("styleMeaning0") && app.at("styleMeaning0")->isVisible());
        app.click("styleMeaning0");
        app.press(Qt::Key_A, Qt::ControlModifier);
        app.type("Key claim");
        app.press(Qt::Key_Return);
        QTRY_COMPARE(app.backend->tabs()->current()->styles()[0].toMap()["meaning"].toString(), "Key claim");
        app.click("addStyle");
        QTRY_COMPARE(app.backend->highlighters()->styles().size(), 6);
        app.press(Qt::Key_Escape);
        QTRY_VERIFY(!app.popup("settings")->property("visible").toBool());

        QMetaObject::invokeMethod(app.window, "run", Q_ARG(QVariant, "meanings"));
        QTRY_VERIFY(app.shown("meanings"));
        auto *field = app.popup("meanings")->property("contentItem").value<QQuickItem *>();
        auto *meaning = item(field, "styleMeaning0");
        QVERIFY(meaning);
        QCOMPARE(meaning->property("text").toString(), "Key claim");
        QTest::mouseClick(app.window, Qt::LeftButton, {}, meaning->mapToScene({20, 10}).toPoint());
        app.press(Qt::Key_A, Qt::ControlModifier);
        app.type("Axiom");
        app.press(Qt::Key_Return);
        QTRY_COMPARE(app.backend->tabs()->current()->styles()[0].toMap()["meaning"].toString(), "Axiom");
        QCOMPARE(app.backend->highlighters()->styles()[0].toMap()["meaning"].toString(), "Key claim");
        QCOMPARE(app.warnings, QStringList());
    }

    void everyPanelOpensAndCloses() {
        App app;
        app.papers();
        app.start();
        QVERIFY(app.open("logic/order.pdf"));
        const QList<QPair<QString, QString>> panels{{"palette", "palette"},     {"shortcuts", "help"}, {"openSettings", "settings"},
                                                    {"editDetails", "details"}, {"askPaper", "ask"},   {"meanings", "meanings"}};
        for (const auto &[command, name] : panels) {
            QMetaObject::invokeMethod(app.window, "run", Q_ARG(QVariant, command));
            QTRY_VERIFY2(app.shown(name), qPrintable(name));
            if (name == "settings") {
                for (const QString pane : {"reading", "library", "highlighters", "notes", "ai", "passwords", "keyboard"}) {
                    app.click("pane-" + pane);
                    QCOMPARE(app.popup(name)->property("pane").toString(), pane);
                    QTest::qWait(30);
                }
            }
            app.press(Qt::Key_Escape);
            QTRY_VERIFY2(!app.popup(name)->property("visible").toBool(), qPrintable(name));
            QVERIFY(app.backend->tabs()->current());
        }
        QCOMPARE(app.warnings, QStringList());
    }

    void aKeyIsRecordedAndTakenFromAnother() {
        App app;
        app.start();
        QMetaObject::invokeMethod(app.window, "openSettings", Q_ARG(QVariant, "keyboard"));
        QTRY_VERIFY(app.at("key-showLibrary"));
        app.click("key-showLibrary");
        app.press(Qt::Key_J, Qt::ControlModifier | Qt::AltModifier);
        QTRY_COMPARE(app.backend->commands()->keysOf("showLibrary"), "Ctrl+Alt+J");
        app.click("key-showLibrary");
        app.press(Qt::Key_K, Qt::ControlModifier);
        QTest::qWait(50);
        QCOMPARE(app.backend->commands()->keysOf("showLibrary"), "Ctrl+Alt+J");
        QVERIFY(!app.shown("palette"));
        app.press(Qt::Key_Escape);
        QTest::qWait(50);
        QVERIFY(app.shown("settings"));
        QCOMPARE(app.warnings, QStringList());
    }

    void pagesFindZoomAndTabsKeepTheirPlace() {
        App app;
        app.papers();
        app.start();
        QVERIFY(app.open("logic/order.pdf"));
        auto *document = app.backend->tabs()->current();
        app.press(Qt::Key_End);
        QTRY_COMPARE(document->page(), 3);
        app.press(Qt::Key_Home);
        QTRY_COMPARE(document->page(), 0);
        app.press(Qt::Key_F, Qt::ControlModifier);
        QTRY_VERIFY(app.at("findField")->hasActiveFocus());
        app.type("filters");
        QTRY_COMPARE(document->hits().size(), 1);
        QTRY_COMPARE(document->page(), 1);
        app.press(Qt::Key_Escape);
        QVERIFY(app.at("pages")->hasActiveFocus());
        QVERIFY(app.backend->tabs()->current());

        for (int i = 0; i < 4; ++i)
            app.press(Qt::Key_Plus, Qt::ControlModifier);
        QTest::qWait(150);
        QCOMPARE(document->page(), 1);
        const double y = app.at("pages")->property("contentY").toDouble();
        QVERIFY(app.open("types.pdf"));
        QTRY_VERIFY(app.at("pages")->property("contentY").toDouble() < y);
        app.press(Qt::Key_Tab, Qt::ControlModifier);
        QTRY_COMPARE(app.backend->tabs()->current(), document);
        QTRY_COMPARE(app.at("pages")->property("contentY").toDouble(), y);

        app.press(Qt::Key_D, Qt::ControlModifier);
        QTRY_COMPARE(app.backend->bookmarks()->all().size(), 1);
        QMetaObject::invokeMethod(app.window, "run", Q_ARG(QVariant, "presentation"));
        QTRY_VERIFY(app.window->property("presenting").toBool());
        QTRY_COMPARE(document->page(), 1);
        app.press(Qt::Key_Right);
        QCOMPARE(document->page(), 2);
        app.press(Qt::Key_Escape);
        QTRY_VERIFY(!app.window->property("presenting").toBool());
        QTRY_COMPARE(document->page(), 2);
        QCOMPARE(app.warnings, QStringList());
    }

    void hjklMoveThePageAndThePapers() {
        App app;
        app.papers();
        app.start();
        QVERIFY(app.shelved());
        app.press(Qt::Key_2, Qt::ControlModifier);
        QTRY_COMPARE(app.at("list")->property("count").toInt(), 3);
        app.at("list")->forceActiveFocus();
        app.press('j');
        QTRY_COMPARE(app.at("list")->property("currentIndex").toInt(), 1);
        app.press('k');
        QTRY_COMPARE(app.at("list")->property("currentIndex").toInt(), 0);

        QVERIFY(app.open("logic/order.pdf"));
        auto *pages = app.at("pages");
        const double top = pages->property("contentY").toDouble();
        app.press('j');
        app.press('j');
        QVERIFY(pages->property("contentY").toDouble() > top + 60);
        app.press('k');
        app.press('k');
        QCOMPARE(pages->property("contentY").toDouble(), top);
        for (int i = 0; i < 12; ++i)
            app.press(Qt::Key_Plus, Qt::ControlModifier);
        QTRY_VERIFY(pages->property("contentWidth").toDouble() > pages->width() + 100);
        const double left = pages->property("contentX").toDouble();
        app.press('l');
        QVERIFY(pages->property("contentX").toDouble() > left);
        app.press('h');
        QCOMPARE(pages->property("contentX").toDouble(), left);
        QCOMPARE(app.warnings, QStringList());
    }

    void theBarNamesTheColourUnderThePointer() {
        App app;
        app.papers();
        app.start();
        QVERIFY(app.open("logic/order.pdf"));
        QVERIFY(app.drag("proof about"));
        QTRY_VERIFY(app.at("markBar")->isVisible());
        auto *swatch = app.at("swatch2");
        QTest::mouseMove(app.window, swatch->mapToScene({15, 16}).toPoint());
        QTRY_VERIFY_WITH_TIMEOUT(app.at("markHint")->isVisible(), 200);
        QVERIFY(app.at("markHint")
                    ->property("text")
                    .toString()
                    .contains(app.backend->tabs()->current()->styles()[2].toMap()["meaning"].toString()));
        QVERIFY(app.at("markHint")->mapToScene({}).y() > app.at("markBar")->mapToScene({}).y() + app.at("markBar")->height());
        QTest::mouseMove(app.window, {5, 300});
        QTRY_VERIFY(!app.at("markHint")->isVisible());
        QCOMPARE(app.warnings, QStringList());
    }

    void coversShowWholePagesAndSayWhatIsMissing() {
        App app;
        app.papers();
        {
            QPdfWriter writer(app.shelf("slide.pdf"));
            writer.setPageSize(QPageSize(QSizeF(400, 75), QPageSize::Point));
            QPainter(&writer).drawText(100, 100, "wide");
        }
        write(app.shelf("pointer.pdf"), "version https://git-lfs.github.com/spec/v1\noid sha256:abc\nsize 9\n");
        app.start();
        QVERIFY(app.shelved(5));
        QTRY_COMPARE_WITH_TIMEOUT(app.at("cover slide.pdf")->property("status").toInt(), 1, 5000);
        QTRY_COMPARE(app.at("cover slide.pdf")->property("fillMode").toInt(), 1);
        QTRY_COMPARE(app.at("cover sets.pdf")->property("fillMode").toInt(), 2);
        QCOMPARE(app.at("why pointer.pdf")->property("text").toString(), "Not downloaded (Git LFS)");
        QCOMPARE(app.warnings, QStringList());
    }

    void rowsAreReusedForPagesOfAnotherShape() {
        App app;
        app.papers();
        for (int i = 0; i < 40; ++i) {
            const QString path = app.shelf(QStringLiteral("z%1.pdf").arg(i, 2, 10, QChar('0')));
            if (i % 2) {
                writeSample(path, {});
                continue;
            }
            QPdfWriter writer(path);
            writer.setPageSize(QPageSize(QSizeF(400, 225), QPageSize::Point));
            QPainter(&writer).drawText(100, 100, "slide");
        }
        app.start();
        QVERIFY(app.shelved(43));
        app.press(Qt::Key_2, Qt::ControlModifier);
        QTRY_COMPARE(app.at("list")->property("count").toInt(), 43);
        app.at("list")->forceActiveFocus();
        for (int i = 0; i < 42; ++i) {
            app.press('j');
            QTest::qWait(20);
        }
        QTRY_COMPARE(app.at("list")->property("currentIndex").toInt(), 42);
        QCOMPARE(app.warnings, QStringList());
    }

    void theNotesFollowThePageAndTakeItThere() {
        App app;
        QList<QStringList> pages;
        for (int page = 1; page <= 24; ++page)
            pages.append({QStringLiteral("Claim %1 holds").arg(page)});
        QDir().mkpath(app.shelf(""));
        writeSample(app.shelf("long.pdf"), {"Long", "Ann", pages});
        app.start();
        app.backend->settings()->set("notesShown", true);
        QVERIFY(app.open("long.pdf"));
        auto *document = app.backend->tabs()->current();
        QList<MarkEdit> edits;
        {
            PdfFile file;
            QVERIFY(file.open(app.shelf("long.pdf")));
            for (int page = 0; page < 24; ++page) {
                MarkEdit edit;
                edit.kind = MarkEdit::Add;
                edit.mark.page = page;
                edit.mark.colour = document->styles()[0].toMap()["colour"].value<QColor>();
                edit.mark.type = "Highlight";
                const PageText text = file.text(page);
                edit.mark.rects = {text.boxes.first().united(text.boxes[4])};
                edits.append(edit);
            }
        }
        QString error;
        QVERIFY2(PdfFile::edit(app.shelf("long.pdf"), edits, &error), qPrintable(error));
        QTRY_COMPARE_WITH_TIMEOUT(document->marks().size(), 24, 8000);
        auto *notes = app.at("notes");
        QTRY_COMPARE(notes->property("count").toInt(), 24);
        const double start = notes->property("contentY").toDouble();
        app.press(Qt::Key_End);
        QTRY_VERIFY(notes->property("contentY").toDouble() > start + 400);
        QTRY_VERIFY(app.at("card23"));
        app.press(Qt::Key_Home);
        QTRY_VERIFY(app.at("card3") && app.at("card3")->isVisible());
        QTest::qWait(500);
        app.click("card3");
        QTRY_COMPARE(document->page(), 3);
        QCOMPARE(document->selectedMark(), document->marks()[3].toMap()["id"].toString());
        QVERIFY(notes->hasActiveFocus());
        app.press('j');
        QTRY_COMPARE(document->page(), 4);
        app.press('k');
        QTRY_COMPARE(document->page(), 3);
        app.press('r');
        QTRY_COMPARE(document->marks()[3].toMap()["styleId"].toString(), document->styles()[1].toMap()["id"].toString());
        QTRY_VERIFY(!document->saving());
        app.press('e');
        QTRY_VERIFY(app.at("noteBox") && app.at("noteBox")->hasActiveFocus());
        app.type("djk");
        app.press(Qt::Key_Return, Qt::ControlModifier);
        QTRY_COMPARE(document->marks()[3].toMap()["note"].toString(), "djk");
        QTRY_VERIFY(!document->saving());
        QTRY_VERIFY(notes->hasActiveFocus());
        app.press('d');
        QTRY_COMPARE(document->marks().size(), 23);
        QCOMPARE(app.warnings, QStringList());
    }

    void theNotesFileSaysWhetherItIsInStep() {
        App app;
        app.papers();
        app.start();
        app.backend->settings()->set("notesShown", true);
        QVERIFY(app.open("logic/order.pdf"));
        QVERIFY(app.drag("proof about"));
        app.press('1');
        const QString notes = app.shelf("logic/order-notes.md");
        QTRY_VERIFY(QFile::exists(notes));
        QTRY_COMPARE(app.backend->notes()->state(), "synced");
        QVERIFY(QFile::remove(notes));
        app.backend->notes()->check();
        QCOMPARE(app.backend->notes()->state(), "stale");
        app.click("syncNotes");
        QTRY_VERIFY(QFile::exists(notes));
        QCOMPARE(app.backend->notes()->state(), "synced");
        app.backend->settings()->set("syncNotesSidecar", false);
        QCOMPARE(app.backend->notes()->state(), "off");
        app.click("syncNotes");
        QTRY_COMPARE(app.backend->notes()->state(), "synced");
        QVERIFY(QFile::remove(notes));
        write(notes, "My own words\n");
        app.backend->notes()->check();
        QCOMPARE(app.backend->notes()->state(), "foreign");
        app.click("exportNotes");
        QTRY_VERIFY(app.popup("exportMenu")->property("opened").toBool());
        QCOMPARE(app.warnings, QStringList());
    }

    void aPassageFoundInTheLibraryIsShownOnItsPage() {
        App app;
        app.papers();
        app.start();
        app.backend->addSources({app.dir.filePath("shelf")});
        QTRY_COMPARE(app.backend->textCount(), 3);
        app.press('/');
        app.type("speaks of");
        QTRY_COMPARE(app.backend->shelf()->count(), 1);
        QTRY_VERIFY(app.at("passage0") && app.at("passage0")->isVisible());
        QVERIFY(app.at("passage0")->property("text").toString().contains("speaks"));
        app.press(Qt::Key_Return);
        QTRY_VERIFY(app.backend->tabs()->current() && app.backend->tabs()->current()->ready());
        QTRY_COMPARE(app.backend->tabs()->current()->page(), 1);
        QTRY_COMPARE(app.backend->tabs()->current()->findText(), "speaks of");
        QTRY_COMPARE(app.backend->tabs()->current()->hits().size(), 1);
        app.press(Qt::Key_Escape);
        QTRY_COMPARE(app.backend->tabs()->currentIndex(), -1);

        app.press(Qt::Key_K, Qt::ControlModifier);
        QTRY_VERIFY(app.shown("palette"));
        app.type("zebra");
        QTRY_VERIFY(app.at("paletteList")->property("count").toInt() > 0);
        app.press(Qt::Key_Return);
        QTRY_VERIFY(app.backend->tabs()->current() && app.backend->tabs()->current()->path() == app.shelf("sets.pdf"));
        QTRY_COMPARE(app.backend->tabs()->current()->page(), 1);
        QCOMPARE(app.warnings, QStringList());
    }

    void tagsAreAddedFilteredRenamedAndRemoved() {
        App app;
        app.papers();
        app.start();
        QVERIFY(app.shelved());
        const QString path = app.at("grid")->property("currentIndex").toInt() >= 0
                                 ? app.backend->shelf()->at(app.at("grid")->property("currentIndex").toInt())["path"].toString()
                                 : QString();

        app.press('t');
        QTRY_VERIFY(app.shown("tagPanel"));
        app.type("to read");
        app.press(Qt::Key_Return);
        app.type("Logic");
        app.press(Qt::Key_Return);
        QCOMPARE(app.backend->shelf()->details(path)["tags"].toStringList(), (QStringList{"Logic", "to read"}));
        app.press(Qt::Key_Return);
        QTRY_VERIFY(!app.shown("tagPanel"));

        auto *cloud = app.at("tagCloud");
        QTRY_VERIFY(cloud->isVisible());
        auto *pill = item(cloud, "tag Logic");
        QVERIFY(pill);
        QTest::qWait(200);
        QTest::mouseClick(app.window, Qt::LeftButton, {}, pill->mapToScene({12, pill->height() / 2}).toPoint());
        QTRY_COMPARE(app.backend->shelf()->count(), 1);
        QCOMPARE(app.backend->shelf()->query(), "tag:\"Logic\"");
        app.backend->shelf()->setQuery("");

        app.press(Qt::Key_K, Qt::ControlModifier);
        QTRY_VERIFY(app.shown("palette"));
        app.type("#read");
        QTRY_COMPARE(app.popup("paletteList")->property("count").toInt(), 1);
        app.press(Qt::Key_Return);
        QTRY_COMPARE(app.backend->shelf()->query(), "tag:\"to read\"");

        app.backend->renameTag("to read", "Logic");
        QCOMPARE(app.backend->shelf()->details(path)["tags"].toStringList(), QStringList{"Logic"});
        QTRY_VERIFY(!app.shown("palette"));
        app.backend->deleteTag("logic");
        QTRY_VERIFY(!cloud->isVisible());
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void twoPapersAreReadSideBySide() {
        App app;
        app.papers();
        app.start();
        QVERIFY(app.open("logic/order.pdf"));
        auto *backend = app.backend.get();
        const auto left = [&] { return app.at("view0"); };
        const auto right = [&] { return app.at("view1"); };
        const auto names = [&] {
            QStringList out;
            for (QObject *tab : backend->tabs()->all())
                out.append(QFileInfo(qobject_cast<Document *>(tab)->path()).completeBaseName());
            return out;
        };
        const auto on = [&](QQuickItem *view) { return item(view, "pages"); };
        QTRY_VERIFY(on(left())->hasActiveFocus());
        app.press(Qt::Key_Backslash, Qt::ControlModifier);
        QCOMPARE(backend->tabs()->split(), 0);
        QTRY_VERIFY(app.at("toast")->property("text").toString().contains("second paper"));

        QVERIFY(app.open("sets.pdf"));
        QVERIFY(app.open("types.pdf"));
        const double whole = left()->width();
        app.press(Qt::Key_Backslash, Qt::ControlModifier);
        QCOMPARE(backend->tabs()->split(), 2);
        QCOMPARE(names(), (QStringList{"order", "types", "sets"}));
        QCOMPARE(app.reading(), "types");
        QTRY_VERIFY(right()->isVisible() && right()->property("ready").toBool() && left()->property("ready").toBool());
        QVERIFY(std::abs(left()->width() - right()->width()) < 3);
        QVERIFY(std::abs(left()->width() + right()->width() + 1 - whole) < 1);

        app.press(Qt::Key_F6);
        QCOMPARE(app.reading(), "sets");
        QTRY_VERIFY(on(right())->hasActiveFocus());
        QVERIFY(app.drag("Sets have elements"));
        app.press('1');
        QTRY_COMPARE(right()->property("doc").value<Document *>()->marks().size(), 1);
        QVERIFY(left()->property("doc").value<Document *>()->marks().isEmpty());
        QTest::mouseClick(app.window, Qt::LeftButton, {}, on(left())->mapToScene({60, 200}).toPoint());
        QCOMPARE(app.reading(), "types");
        QTRY_VERIFY(on(left())->hasActiveFocus());

        app.press(Qt::Key_Tab, Qt::ControlModifier);
        QCOMPARE(app.reading(), "order");
        QCOMPARE(right()->property("doc").value<Document *>()->path(), QFileInfo(app.shelf("sets.pdf")).canonicalFilePath());
        QTRY_VERIFY(left()->property("ready").toBool());
        for (int i = 0; i < 5; ++i)
            app.press('j');
        QTRY_VERIFY(on(left())->property("contentY").toDouble() > 100);
        QCOMPARE(on(right())->property("contentY").toDouble(), 0);

        backend->tabs()->openBeside(app.shelf("logic/order.pdf"));
        QCOMPARE(names(), (QStringList{"types", "sets", "order"}));
        QCOMPARE(backend->tabs()->pane(), 1);
        QCOMPARE(app.reading(), "order");
        QTRY_VERIFY(on(right())->property("contentY").toDouble() > 100);
        backend->tabs()->close(0);
        QCOMPARE(backend->tabs()->split(), 0);
        QCOMPARE(names(), (QStringList{"sets", "order"}));
        QCOMPARE(app.reading(), "order");
        QTRY_VERIFY(!right()->isVisible());
        QTRY_VERIFY(on(left())->property("contentY").toDouble() > 100);
        QTRY_VERIFY(on(left())->hasActiveFocus());
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void aSplitIsRememberedAndEndsFromTheLibrary() {
        App app;
        app.papers();
        app.start();
        QVERIFY(app.shelved());
        QVERIFY(app.open("sets.pdf"));
        app.press(Qt::Key_Escape);
        QTRY_COMPARE(app.backend->tabs()->currentIndex(), -1);
        QTRY_VERIFY(app.at("grid")->hasActiveFocus());
        app.press(Qt::Key_Return, Qt::ShiftModifier);
        QCOMPARE(app.backend->tabs()->split(), 1);
        QCOMPARE(app.backend->tabs()->pane(), 1);
        QCOMPARE(app.reading(), "order");
        app.backend->settings()->set("splitShare", 30);
        QTRY_VERIFY(app.at("view0")->width() < app.at("view1")->width() / 2);

        const auto again = [&] {
            app.engine.reset();
            app.backend.reset();
            QCoreApplication::removeTranslator(app.translator.get());
            app.start();
        };
        again();
        QCOMPARE(app.backend->tabs()->split(), 1);
        QCOMPARE(app.backend->tabs()->pane(), 1);
        QCOMPARE(app.reading(), "order");
        QTRY_VERIFY(app.at("view0")->property("ready").toBool() && app.at("view1")->property("ready").toBool());

        app.press(Qt::Key_Escape);
        QTRY_COMPARE(app.backend->tabs()->currentIndex(), -1);
        again();
        QCOMPARE(app.backend->tabs()->split(), 1);
        QVERIFY(!app.backend->tabs()->current());
        QTRY_COMPARE(app.backend->shelf()->count(), 3);
        QTRY_VERIFY(app.at("grid")->hasActiveFocus());
        app.press(Qt::Key_Return);
        QCOMPARE(app.backend->tabs()->split(), 0);
        QCOMPARE(app.backend->tabs()->all().size(), 2);
        QVERIFY(app.backend->tabs()->current());

        app.backend->tabs()->toggleSplit();
        app.press(Qt::Key_F5);
        QVERIFY(app.window->property("presenting").toBool());
        QTRY_VERIFY(app.at("view0")->isVisible() && !app.at("view1")->isVisible());
        app.press(Qt::Key_Escape);
        QTRY_VERIFY(app.at("view0")->isVisible() && app.at("view1")->isVisible());
        app.backend->tabs()->closeAll();
        QCOMPARE(app.backend->tabs()->split(), 0);
        QTRY_VERIFY(!app.at("view1")->isVisible());
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void aCitationIsLookedUpKeptAndExported() {
        App app;
        app.papers();
        app.start();
        QStringList asked;
        app.backend->citations()->lookup().setFetch([&](const QNetworkRequest &request,
                                                        const std::function<void(const Lookup::Reply &)> &then) {
            asked.append(request.url().host());
            const bool order = request.url().query(QUrl::FullyDecoded).contains("Order");
            then(
                {200,
                 QByteArray(
                     R"({"message":{"items":[{"type":"journal-article","title":["Order Theory"],"author":[{"given":"Ada","family":"Birkhoff"}],"issued":{"date-parts":[[1940]]},"container-title":["Algebra Notes"],"DOI":"10.1/x"}]}})")
                     .replace(order ? "" : "Order Theory", order ? "" : "Elsewhere"),
                 0});
        });
        app.backend->citations()->setPause(1);
        QSignalSpy said(app.backend.get(), &Backend::message);
        QVERIFY(app.shelved());
        QVERIFY(app.open("logic/order.pdf"));
        QTRY_VERIFY(app.at("pages")->hasActiveFocus());

        app.press('b');
        QVERIFY(QGuiApplication::clipboard()->text().startsWith("@article{birkhoff:2021:order,"));
        app.press('B', Qt::ShiftModifier);
        QTRY_VERIFY(app.shown("citationPanel"));
        QVERIFY(app.at("verdict")->property("text").toString().contains("journal"));
        app.click("lookUp");
        auto *box = app.at("citationBox");
        QTRY_VERIFY(box->property("text").toString().contains("Algebra Notes"));
        QVERIFY(app.at("verdict")->property("text").toString().startsWith("Complete"));
        QCOMPARE(asked, QStringList{"api.crossref.org"});

        app.press(Qt::Key_Escape);
        QTRY_VERIFY(!app.popup("citationPanel")->property("visible").toBool());
        QVERIFY(!app.backend->citations()->of(app.shelf("logic/order.pdf"))["kept"].toBool());
        app.press('B', Qt::ShiftModifier);
        QTRY_VERIFY(app.shown("citationPanel"));
        QVERIFY(box->property("text").toString().contains("Algebra Notes"));
        app.press(Qt::Key_S, Qt::ControlModifier);
        const QVariantMap kept = app.backend->citations()->of(app.shelf("logic/order.pdf"));
        QCOMPARE(kept["origin"].toString(), "Crossref");
        QVERIFY(kept["text"].toString().contains("birkhoff:1940:order"));
        app.press(Qt::Key_Escape);
        QTRY_VERIFY(!app.popup("citationPanel")->property("visible").toBool());

        app.backend->tabs()->setCurrentIndex(-1);
        app.press(Qt::Key_B, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(app.shown("bibliographyPanel"));
        QCOMPARE(app.popup("bibliography")->property("count").toInt(), 3);
        QCOMPARE(app.backend->citations()->incomplete(), 2);
        said.clear();
        app.backend->citations()->completeAll(false);
        QTRY_VERIFY(!app.backend->citations()->working());
        QCOMPARE(said.last()[0].toString(), "Completed 0 of 2 citations.");
        const QString file = app.backend->citations()->document();
        QVERIFY(file.contains("journal = {Algebra Notes}"));
        QVERIFY(file.contains("is missing journal required by biblatex"));
        const QString other = app.shelf("sets.pdf");
        const QString key = app.backend->citations()->judge(app.backend->citations()->of(other)["text"].toString())["key"].toString();
        QVERIFY(app.backend->citations()->keep(app.shelf("types.pdf"), "@misc{" + key + ", title={T}}", "you"));
        QVERIFY(app.backend->citations()->document().contains('{' + key + "a,"));
        app.backend->citations()->forget(app.shelf("types.pdf"));
        QVERIFY(!app.backend->citations()->document().contains('{' + key + "a,"));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void papersAreRenamedAndNamedBack() {
        App app;
        app.papers();
        app.start();
        QVERIFY(app.shelved());
        QSignalSpy said(app.backend.get(), &Backend::message);
        QVERIFY(app.open("sets.pdf"));
        QVERIFY(app.drag("have elements"));
        app.press('1');
        QTRY_VERIFY(QFile::exists(app.shelf("sets-notes.md")));
        app.backend->tabs()->setCurrentIndex(-1);

        app.press(Qt::Key_F2, Qt::ControlModifier);
        QTRY_VERIFY(app.shown("renamePanel"));
        app.backend->settings()->set("namePattern", "[author:surname]-[title]");
        auto *renames = app.backend->renames();
        QTRY_VERIFY(renames->count() == 3 && !renames->working());
        QTRY_COMPARE(renames->data(renames->index(2), Renames::Name).toString(), "m-type-systems.pdf");
        app.click("choose2");
        QCOMPARE(renames->chosen(), 2);
        auto *list = app.popup("renames");
        QMetaObject::invokeMethod(list, "forceActiveFocus");
        list->setProperty("currentIndex", 0);
        app.press(Qt::Key_Return);
        QTRY_VERIFY(app.at("newName"));
        app.type("mine");
        app.press(Qt::Key_Return);
        QCOMPARE(renames->data(renames->index(0), Renames::Name).toString(), "mine.pdf");
        app.press(Qt::Key_Return, Qt::ControlModifier);
        QTRY_VERIFY(!app.popup("renamePanel")->property("visible").toBool());
        QCOMPARE(said.last()[0].toString(), "Renamed 2 papers.");
        QVERIFY(QFile::exists(app.shelf("logic/mine.pdf")));
        QVERIFY(QFile::exists(app.shelf("h-naive-sets.pdf")));
        QVERIFY(QFile::exists(app.shelf("h-naive-sets-notes.md")));
        QVERIFY(QFile::exists(app.shelf("types.pdf")));

        app.backend->tabs()->setCurrentIndex(0);
        QCOMPARE(app.backend->tabs()->current()->path(), app.shelf("h-naive-sets.pdf"));
        QCOMPARE(app.backend->tabs()->current()->marks().size(), 1);
        app.backend->tabs()->current()->undo();
        QTRY_COMPARE(app.saved("h-naive-sets.pdf").size(), 0);
        app.backend->tabs()->setCurrentIndex(-1);

        app.press(Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(app.shown("confirm"));
        app.click("confirmYes");
        QTRY_VERIFY(QFile::exists(app.shelf("sets.pdf")));
        QTRY_COMPARE(said.last()[0].toString(), "2 papers have their old names again.");
        QVERIFY(QFile::exists(app.shelf("logic/order.pdf")));
        QCOMPARE(app.backend->shelf()->count(), 3);
        QTRY_VERIFY(!app.popup("confirm")->property("visible").toBool());

        QVERIFY(app.open("types.pdf"));
        app.press(Qt::Key_F2);
        QTRY_VERIFY(app.at("newName"));
        app.type("systems of types");
        app.press(Qt::Key_Return);
        QTRY_COMPARE(app.reading(), "systems of types");
        QVERIFY(QFile::exists(app.shelf("systems of types.pdf")));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void anOpenPaperFollowsAnAgentsRename() {
        App app;
        app.papers();
        app.start();
        QVERIFY(app.shelved());
        QVERIFY(app.open("sets.pdf"));
        QVERIFY(app.drawn("sets.pdf"));
        app.backend->changeTags(app.shelf("sets.pdf"), {"logic"}, {});
        const Places places{app.dir.filePath("data"), app.dir.filePath("config"), app.dir.filePath("cache"), {}};
        {
            Library library(places.data + "/library.sqlite");
            QList<Move> done;
            QCOMPARE(library.moveFiles({{app.shelf("sets.pdf"), app.shelf("naive-sets.pdf")}}, &done), QStringList());
        }
        Instance::tell(places.instance(), {{"refresh", true}, {"files", true}});
        auto *document = qobject_cast<Document *>(app.backend->tabs()->all().first());
        QTRY_COMPARE(document->path(), app.shelf("naive-sets.pdf"));
        QVERIFY(app.drawn("naive-sets.pdf"));
        QTRY_COMPARE(app.backend->shelf()->details(app.shelf("naive-sets.pdf"))["tags"].toStringList(), QStringList{"logic"});
        QCOMPARE(app.backend->shelf()->count(), 3);
        QCOMPARE(app.backend->tabs()->all().size(), 1);
        app.backend->tabs()->setCurrentIndex(-1);
        app.press(Qt::Key_Z, Qt::ControlModifier);
        QTRY_VERIFY(app.shown("confirm"));
        app.click("confirmYes");
        QTRY_COMPARE(document->path(), app.shelf("sets.pdf"));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void copiesAreComparedAndTrashed() {
        App app;
        app.papers();
        const QByteArray before = qgetenv("XDG_DATA_HOME");
        QDir().mkpath(app.dir.filePath("home"));
        qputenv("XDG_DATA_HOME", app.dir.filePath("home").toUtf8());
        const auto restore = qScopeGuard([&] { before.isEmpty() ? qunsetenv("XDG_DATA_HOME") : qputenv("XDG_DATA_HOME", before); });
        QVERIFY(QFile::copy(app.shelf("sets.pdf"), app.shelf("logic/sets.pdf")));
        writeSample(app.shelf("types (1).pdf"), {"Type Systems", "Per M", {{"Types have terms and more"}, {"A second page"}}});
        app.start();
        QSignalSpy said(app.backend.get(), &Backend::message);
        QVERIFY(app.shelved(5));
        app.backend->changeTags(app.shelf("logic/sets.pdf"), {"thesis"}, {});
        QVERIFY(app.open("logic/sets.pdf"));
        app.backend->tabs()->setCurrentIndex(-1);
        said.clear();

        app.press(Qt::Key_D, Qt::ControlModifier);
        QTRY_VERIFY(app.shown("duplicatesPanel"));
        auto *duplicates = app.backend->duplicates();
        QTRY_VERIFY(!duplicates->working());
        QCOMPARE(duplicates->count(), 2);
        QCOMPARE(duplicates->identical(), 1);
        const auto keeper = [&] { return duplicates->data(duplicates->index(0), Duplicates::Keeper).toString(); };
        QTRY_COMPARE(app.popup("duplicates")->property("currentIndex").toInt(), 0);
        QCOMPARE(keeper(), app.shelf("logic/sets.pdf"));
        app.press(Qt::Key_Right);
        QCOMPARE(keeper(), app.shelf("sets.pdf"));
        app.click("trashOthers");
        QTRY_VERIFY(!QFile::exists(app.shelf("logic/sets.pdf")));
        QVERIFY(QFile::exists(app.dir.filePath("home/Trash/files/sets.pdf")));
        QTRY_COMPARE(said.size(), 1);
        QCOMPARE(said[0][0].toString(), "1 paper is in the trash.");
        QCOMPARE(app.backend->tabs()->all().size(), 0);
        QCOMPARE(app.backend->shelf()->count(), 4);
        QCOMPARE(app.backend->shelf()->details(app.shelf("sets.pdf"))["tags"].toStringList(), QStringList{"thesis"});
        QTRY_COMPARE(duplicates->count(), 1);
        app.press('n');
        QTRY_COMPARE(duplicates->count(), 0);
        QVERIFY(QFile::exists(app.shelf("types (1).pdf")));
        duplicates->look();
        QTRY_VERIFY(!duplicates->working());
        QCOMPARE(duplicates->count(), 0);
        QCOMPARE(duplicates->dismissed(), 1);
        app.press(Qt::Key_Escape);
        QTRY_VERIFY(!app.popup("duplicatesPanel")->property("visible").toBool());

        said.clear();
        QVERIFY(QFile::copy(app.shelf("sets.pdf"), app.shelf("logic/again.pdf")));
        QTRY_COMPARE(said.size(), 1);
        QVERIFY(said[0][0].toString().startsWith("again.pdf is the same file as "));
        QVERIFY2(app.warnings.isEmpty(), qPrintable(app.warnings.join('\n')));
    }

    void anAnswerIsKeptAsAReply() {
        App app;
        app.papers();
        write(app.dir.filePath("bin/omarchy"), "#!/bin/bash\n[ \"$1\" = default ] && echo claude || echo '[]'\n");
        write(
            app.dir.filePath("bin/omarchy-agent-account-exec"),
            "#!/bin/bash\ncat > \"$(dirname \"$0\")/asked\"\necho '{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"It lists elements.\"}'\n");
        write(app.dir.filePath("bin/claude"), "#!/bin/bash\n");
        for (const QString name : {"omarchy", "omarchy-agent-account-exec", "claude"})
            QFile::setPermissions(app.dir.filePath("bin/" + name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const QByteArray path = qgetenv("PATH");
        qputenv("PATH", app.dir.filePath("bin").toUtf8() + ":" + path);
        const auto restore = qScopeGuard([&] { qputenv("PATH", path); });
        app.start();
        QVERIFY(app.open("sets.pdf"));
        QVERIFY(app.drag("have elements"));
        app.press('1');
        QTRY_COMPARE(app.backend->tabs()->current()->marks().size(), 1);
        QTRY_VERIFY(!app.backend->tabs()->current()->selectedMark().isEmpty());
        app.press('a');
        QTRY_VERIFY(app.shown("ask"));
        QTRY_COMPARE(app.backend->assistant()->agent()->name(), "Claude");
        QTest::qWait(200);
        QVERIFY(!QFile::exists(app.dir.filePath("bin/asked")));
        app.press(Qt::Key_Return);
        QTRY_COMPARE(app.backend->assistant()->agent()->answer(), "It lists elements.");
        QTRY_VERIFY(!app.backend->assistant()->agent()->running());
        app.backend->assistant()->keepAnswer();
        QTRY_VERIFY(app.saved("sets.pdf")[0].note.contains("It lists elements."));
        QTRY_COMPARE(app.backend->tabs()->current()->marks()[0].toMap()["replies"].toList().size(), 1);
        QCOMPARE(app.warnings, QStringList());
    }

    void theWindowSpeaksSpanish() {
        App app;
        app.papers();
        app.start("es");
        app.backend->addSources({app.dir.filePath("shelf")});
        QTRY_COMPARE(app.at("tally")->property("text").toString(), "3 artículos");
        QCOMPARE(app.warnings, QStringList());
    }
};

QTEST_MAIN(WindowTests)
#include "window_tests.moc"
