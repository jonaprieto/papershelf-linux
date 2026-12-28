import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1200
    height: 800
    minimumWidth: 560
    minimumHeight: 420
    visible: true
    title: backend.tabs.current ? backend.tabs.current.title + " - PaperShelf" : "PaperShelf"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property var app: Qt.application
    readonly property var focused: activeFocusItem
    readonly property var mainView: backend.tabs.current ? reader : library
    readonly property bool rightToLeft: app.layoutDirection === Qt.RightToLeft
    readonly property bool reading: backend.tabs.current !== null
    readonly property bool blocked: finder.visible || shortcuts.visible || settingsPanel.visible || askPanel.visible || detailsPanel.visible || tagPanel.visible || citationPanel.visible || bibliography.visible || renamePanel.visible || duplicatesPanel.visible || meanings.visible || question.visible
    readonly property bool typing: focused !== null && focused.cursorPosition !== undefined && focused.readOnly !== true
    readonly property PageView reader: readerPane.active
    readonly property alias rails: readerPane
    readonly property QtObject paper: backend.tabs.current
    readonly property color pageColour: ({
            "sepia": "#faedd1",
            "tint": "#6b665c",
            "night": "#000000"
        })[backend.settings.pageColour] || "#ffffff"
    property bool presenting: false
    property int before: Window.Windowed

    onPaperChanged: {
        if (!paper && presenting)
            present(false);
        Qt.callLater(() => paper ? reader.focusPages() : library.focusList());
    }

    function say(text) {
        toast.show(text);
    }
    function openSettings(pane) {
        if (pane)
            settingsPanel.pane = pane;
        settingsPanel.open();
    }
    function editDetails(path) {
        if (path)
            detailsPanel.edit(path);
    }
    function editTags(path) {
        if (path)
            tagPanel.edit(path);
    }
    function colourBibtex(document) {
        backend.citations.colour(document, theme.accent, theme.colors.green || theme.foreground, theme.colors.blue || theme.foreground, theme.colors.red || theme.foreground);
    }
    function editCitation(path) {
        if (path)
            citationPanel.edit(path);
    }
    function showTag(name) {
        backend.tabs.currentIndex = -1;
        backend.shelf.query = "tag:\"" + name + "\"";
        library.focusList();
    }
    function tagColour(name) {
        let hash = 5381;
        for (const letter of name.toLowerCase())
            hash = (hash * 33 + letter.codePointAt(0)) % 4294967296;
        return theme.colors[["yellow", "blue", "green", "cyan", "red", "magenta"][hash % 6]] || theme.accent;
    }
    function confirm(text, action, then) {
        question.text = text;
        question.action = action;
        question.then = then;
        question.open();
    }
    function size(bytes) {
        return bytes >= 1e6 ? qsTr("%1 MB").arg((bytes / 1e6).toLocaleString(Qt.locale(), 'f', 1)) : qsTr("%1 kB").arg(Math.max(1, Math.round(bytes / 1e3)).toLocaleString(Qt.locale(), 'f', 0));
    }
    function undoRename() {
        backend.renames.countUndoable();
        const papers = backend.renames.undoable;
        if (papers === 0)
            say(qsTr("There is no renaming to undo."));
        else
            confirm(qsTr("Give %Ln papers their old names back?", "", papers), qsTr("Undo"), () => backend.renames.undo());
    }
    function trash(path) {
        confirm(qsTr("Move “%1” to the trash? The file leaves its folder.").arg(path.substring(path.lastIndexOf("/") + 1)), qsTr("Move to the trash"), () => backend.trash(path));
    }
    function markedSnippet(text) {
        return text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/\u0002/g, "<b>").replace(/\u0003/g, "</b>");
    }
    function present(on) {
        if (on === presenting)
            return;
        if (on)
            before = win.visibility;
        presenting = on;
        win.visibility = on ? Window.FullScreen : before;
        reader.focusPages();
    }
    function stepOut() {
        const doc = backend.tabs.current;
        if (presenting)
            present(false);
        else if (doc && doc.hasSelection)
            doc.clearSelection();
        else if (doc && doc.selectedMark !== "")
            doc.selectedMark = "";
        else if (rails.armed !== "" && doc)
            rails.armed = "";
        else if (doc)
            backend.tabs.currentIndex = -1;
        else if (backend.shelf.query !== "")
            backend.shelf.query = "";
        else
            library.focusList();
    }

    function run(id) {
        const doc = backend.tabs.current;
        const ready = doc !== null && doc.ready;
        const settings = backend.settings;
        const path = doc ? doc.path : library.selectedPath;
        if (id.startsWith("highlight")) {
            reader.mark(parseInt(id.substring(9)) - 1);
            return;
        }
        switch (id) {
        case "palette":
            finder.show("");
            break;
        case "focusSearch":
            backend.tabs.currentIndex = -1;
            library.focusSearch();
            break;
        case "showLibrary":
            backend.tabs.currentIndex = -1;
            break;
        case "nextTab":
            backend.tabs.step(1);
            break;
        case "previousTab":
            backend.tabs.step(-1);
            break;
        case "back":
            if (ready)
                reader.step(-1);
            break;
        case "forward":
            if (ready)
                reader.step(1);
            break;
        case "shortcuts":
            shortcuts.open();
            break;
        case "moveDown":
            mainView.nudge(0, 1);
            break;
        case "moveUp":
            mainView.nudge(0, -1);
            break;
        case "moveLeft":
            mainView.nudge(-1, 0);
            break;
        case "moveRight":
            mainView.nudge(1, 0);
            break;
        case "openSettings":
            openSettings("");
            break;
        case "quit":
            win.close();
            break;
        case "viewCovers":
            library.show("covers");
            break;
        case "viewList":
            library.show("list");
            break;
        case "toggleSidebar":
            settings.sidebarShown = !settings.sidebarShown;
            break;
        case "toggleContents":
            settings.contentsShown = !settings.contentsShown;
            break;
        case "toggleNotes":
            settings.notesShown = !settings.notesShown;
            break;
        case "presentation":
            present(!presenting);
            break;
        case "fullScreen":
            win.visibility = win.visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen;
            break;
        case "pageColourNormal":
            settings.pageColour = "normal";
            break;
        case "pageColourSepia":
            settings.pageColour = "sepia";
            break;
        case "pageColourTint":
            settings.pageColour = "tint";
            break;
        case "pageColourNight":
            settings.pageColour = "night";
            break;
        case "findInDocument":
            rails.contentsRail.find();
            break;
        case "findNext":
            if (ready)
                doc.stepHit(1);
            break;
        case "findPrevious":
            if (ready)
                doc.stepHit(-1);
            break;
        case "goToPage":
            finder.show(":");
            break;
        case "nextPage":
            reader.turn(1);
            break;
        case "previousPage":
            reader.turn(-1);
            break;
        case "firstPage":
            reader.goToPage(0, true);
            break;
        case "lastPage":
            if (ready)
                reader.goToPage(doc.pageCount - 1, true);
            break;
        case "zoomIn":
            reader.zoom(1.15);
            break;
        case "zoomOut":
            reader.zoom(1 / 1.15);
            break;
        case "fitWidth":
            reader.fit("width");
            break;
        case "fitPage":
            reader.fit("page");
            break;
        case "actualSize":
            reader.fit("actual");
            break;
        case "toggleBookmark":
            backend.bookmarks.toggle();
            break;
        case "showBookmarks":
            settings.contentsMode = "bookmarks";
            settings.contentsShown = true;
            break;
        case "showOutline":
            settings.contentsMode = "outline";
            settings.contentsShown = true;
            break;
        case "showThumbnails":
            settings.contentsMode = "pages";
            settings.contentsShown = true;
            break;
        case "closeTab":
            backend.tabs.close(backend.tabs.currentIndex);
            break;
        case "toggleSplit":
            backend.tabs.toggleSplit();
            break;
        case "otherPane":
            backend.tabs.otherPane();
            break;
        case "openBeside":
            if (path !== "")
                backend.tabs.openBeside(path);
            break;
        case "closeAllTabs":
            backend.tabs.closeAll();
            break;
        case "armHighlighter":
            if (ready && doc.canMark)
                rails.armed = rails.armed === "" ? reader.lastStyle() : "";
            else if (ready)
                say(doc.whyNoMarks);
            break;
        case "addNote":
            reader.writeNote();
            break;
        case "reply":
            if (ready && doc.selectedMark !== "") {
                settings.notesShown = true;
                rails.notesRail.edit("reply");
            }
            break;
        case "askAI":
            askPanel.ask("selection");
            break;
        case "askNotes":
            askPanel.ask("notes");
            break;
        case "askPaper":
            askPanel.ask("paper");
            break;
        case "meanings":
            if (doc)
                meanings.open();
            break;
        case "focusNotes":
            settings.notesShown = true;
            Qt.callLater(rails.notesRail.focusList);
            break;
        case "focusPages":
            reader.focusPages();
            break;
        case "syncNotes":
            backend.notes.sync();
            break;
        case "nextMark":
            if (ready)
                doc.stepMark(1, rails.notesRail.onlyStyle);
            break;
        case "previousMark":
            if (ready)
                doc.stepMark(-1, rails.notesRail.onlyStyle);
            break;
        case "deleteMark":
            if (ready && doc.selectedMark !== "")
                doc.deleteMark(doc.selectedMark);
            break;
        case "deleteAllMarks":
            if (ready && doc.marks.length > 0)
                confirm(qsTr("Delete every mark and note in this paper? You can undo it until you close the tab."), qsTr("Delete"), () => doc.deleteAllMarks());
            break;
        case "copyText":
            if (ready)
                backend.copy(doc.hasSelection ? doc.selectedText : doc.mark(doc.selectedMark).quoted || "");
            break;
        case "undo":
            if (ready)
                doc.undo();
            break;
        case "redo":
            if (ready)
                doc.redo();
            break;
        case "copyNotes":
            backend.copyNotes();
            break;
        case "exportNotes":
            backend.exportNotes();
            break;
        case "openNotesFile":
            backend.notes.openFile();
            break;
        case "openFile":
            backend.pickFile();
            break;
        case "addSource":
            backend.pickFolder();
            break;
        case "refresh":
            backend.rescan();
            break;
        case "openSelected":
            library.openSelected();
            break;
        case "clearFilters":
            backend.shelf.clear();
            break;
        case "editDetails":
            editDetails(path);
            break;
        case "editTags":
            editTags(path);
            break;
        case "copyCitation":
            if (path !== "")
                backend.copyCitation(path);
            break;
        case "showCitation":
            editCitation(path);
            break;
        case "viewBibliography":
            bibliography.show();
            break;
        case "copyBibliography":
            if (!bibliography.visible)
                backend.citations.gather();
            backend.copy(backend.citations.document(), qsTr("Copied %Ln citations", "", backend.citations.count));
            break;
        case "saveBibliography":
            if (!bibliography.visible)
                backend.citations.gather();
            backend.exportBibliography();
            break;
        case "rename":
            if (path !== "")
                renamePanel.show(path);
            break;
        case "renameListed":
            renamePanel.show("");
            break;
        case "duplicates":
            duplicatesPanel.show();
            break;
        case "undoRename":
            undoRename();
            break;
        case "trash":
            if (path !== "")
                trash(path);
            break;
        case "showInFiles":
            if (path !== "")
                backend.showInFiles(path);
            break;
        case "copyPath":
            backend.copy(path);
            break;
        case "copyName":
            backend.copy(path.substring(path.lastIndexOf("/") + 1));
            break;
        }
    }

    Instantiator {
        model: backend.commands.bindings
        delegate: Shortcut {
            required property var modelData
            sequence: modelData.sequence
            enabled: !win.blocked && !(modelData.plain && win.typing) && (modelData.scope === "anywhere" || modelData.scope === "reader" === win.reading)
            onActivated: win.run(modelData.id)
        }
    }
    Shortcut {
        sequence: "Escape"
        enabled: !win.blocked && !win.typing
        onActivated: win.stepOut()
    }

    Connections {
        target: backend
        function onMessage(text) {
            win.say(text);
        }
        function onRaiseWanted() {
            win.show();
            win.raise();
            win.requestActivate();
        }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 40
                visible: !win.presenting
                color: theme.background

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 6
                    anchors.rightMargin: 6
                    spacing: 2

                    IconBtn {
                        glyph: "sidebar"
                        visible: !win.reading
                        chosen: backend.settings.sidebarShown
                        tip: qsTr("Sidebar")
                        onClicked: win.run("toggleSidebar")
                    }
                    Btn {
                        text: qsTr("Library")
                        chosen: !win.reading
                        onClicked: backend.tabs.currentIndex = -1
                    }

                    TabStrip {
                        objectName: "tabs"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 1
                    }
                    Rectangle {
                        visible: backend.tabs.split > 0
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: 22
                        color: theme.line
                    }
                    TabStrip {
                        objectName: "tabs1"
                        pane: 1
                        visible: backend.tabs.split > 0
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 1
                    }

                    IconBtn {
                        glyph: "search"
                        tip: qsTr("Papers and commands") + "  " + backend.commands.keysOf("palette")
                        onClicked: finder.show("")
                    }
                    IconBtn {
                        glyph: "gear"
                        tip: qsTr("Settings")
                        onClicked: win.openSettings("")
                    }
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: theme.line
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Sidebar {
                    id: sidebar
                    readonly property bool shown: backend.settings.sidebarShown && !win.reading
                    anchors {
                        left: parent.left
                        top: parent.top
                        bottom: parent.bottom
                    }
                    width: shown ? Math.min(backend.settings.sidebarWidth, parent.width * 0.45) : 0
                    visible: shown
                    onTagChosen: name => library.filterByTag(name)
                    onChosen: {
                        backend.tabs.currentIndex = -1;
                        library.focusList();
                    }
                }
                Splitter {
                    key: "sidebarWidth"
                    visible: sidebar.shown
                    anchors {
                        left: sidebar.right
                        leftMargin: -4
                        top: parent.top
                        bottom: parent.bottom
                    }
                }
                LibraryPane {
                    id: library
                    anchors {
                        left: sidebar.right
                        right: parent.right
                        top: parent.top
                        bottom: parent.bottom
                    }
                    visible: !win.reading
                }
                ReaderPane {
                    id: readerPane
                    anchors.fill: parent
                    visible: win.reading
                    presenting: win.presenting
                }
                DropArea {
                    anchors.fill: parent
                    keys: ["text/uri-list"]
                    onDropped: drop => {
                        if (win.reading && readerPane.split && readerPane.paneAt(drop.x) !== backend.tabs.pane)
                            backend.tabs.otherPane();
                        backend.dropped(drop.urls);
                    }
                }
            }
        }

        Rectangle {
            id: toast
            objectName: "toast"
            property string text: ""
            function show(message) {
                text = message;
                fade.restart();
                opacity = 1;
            }
            anchors {
                bottom: parent.bottom
                horizontalCenter: parent.horizontalCenter
                bottomMargin: 20
            }
            width: Math.min(toastLabel.implicitWidth + 32, parent.width - 40)
            height: toastLabel.implicitHeight + 18
            radius: Math.min(8, theme.radius)
            color: theme.foreground
            opacity: 0
            visible: opacity > 0
            Behavior on opacity {
                NumberAnimation {
                    duration: 120
                }
            }
            Timer {
                id: fade
                interval: 2200 + toast.text.length * 35
                onTriggered: toast.opacity = 0
            }
            Label {
                id: toastLabel
                anchors.centerIn: parent
                width: Math.min(implicitWidth, toast.parent.width - 72)
                text: toast.text
                color: theme.background
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: Look.body
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
            }
        }
    }

    PalettePanel {
        id: finder
        objectName: "palette"
    }
    ShortcutsPanel {
        id: shortcuts
        objectName: "help"
    }
    SettingsPanel {
        id: settingsPanel
        objectName: "settings"
    }
    AskPanel {
        id: askPanel
        objectName: "ask"
    }
    DetailsPanel {
        id: detailsPanel
        objectName: "details"
    }
    BibliographyPanel {
        id: bibliography
        objectName: "bibliographyPanel"
    }
    RenamePanel {
        id: renamePanel
        objectName: "renamePanel"
    }
    DuplicatesPanel {
        id: duplicatesPanel
        objectName: "duplicatesPanel"
    }
    CitationPanel {
        id: citationPanel
        objectName: "citationPanel"
    }
    TagPanel {
        id: tagPanel
        objectName: "tagPanel"
    }
    MeaningsPanel {
        id: meanings
        objectName: "meanings"
        doc: win.paper
    }
    Panel {
        id: question
        objectName: "confirm"
        property string text: ""
        property string action: ""
        property var then: null
        anchors.centerIn: Overlay.overlay
        width: Math.min(420, win.width - 40)
        contentItem: ColumnLayout {
            spacing: 16
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            Label {
                Layout.fillWidth: true
                text: question.text
                wrapMode: Text.Wrap
                font.pixelSize: Look.body
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                Btn {
                    text: qsTr("Cancel")
                    onClicked: question.close()
                }
                Btn {
                    objectName: "confirmYes"
                    primary: true
                    text: question.action
                    onClicked: {
                        question.close();
                        question.then();
                    }
                }
            }
        }
    }
}
