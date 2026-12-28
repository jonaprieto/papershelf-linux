import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Item {
    id: pane
    readonly property var shelf: backend.shelf
    property bool coversAnyway: false
    readonly property bool covers: backend.settings.viewMode === "covers" && (!shelf.inText || coversAnyway)
    readonly property var view: covers ? grid : list
    readonly property string selectedPath: view.currentIndex >= 0 && view.currentIndex < shelf.count ? pathAt(view.currentIndex) : ""
    property string keptPath: ""
    property int tick: 0

    readonly property var orders: ({
            "folder": qsTr("Folder"),
            "title": qsTr("Title"),
            "author": qsTr("Author"),
            "year": qsTr("Year"),
            "name": qsTr("File name"),
            "size": qsTr("Size"),
            "pages": qsTr("Pages"),
            "modified": qsTr("Modified"),
            "added": qsTr("Added"),
            "opened": qsTr("Opened")
        })

    onViewChanged: if (!search.activeFocus && !win.reading)
        Qt.callLater(focusList)
    Component.onCompleted: focusList()

    function pathAt(row) {
        return tick >= 0 ? (shelf.at(row).path || "") : "";
    }
    function focusSearch() {
        search.forceActiveFocus();
        search.selectAll();
    }
    function focusList() {
        view.forceActiveFocus();
    }
    function openSelected() {
        if (selectedPath !== "")
            openRow(view.currentIndex);
    }
    function openRow(row) {
        const paper = shelf.at(row);
        backend.tabs.joinPanes();
        backend.tabs.open(paper.path, paper.hitPage > 0 ? paper.hitPage - 1 : -1, paper.hitWords);
    }
    function show(mode) {
        coversAnyway = mode === "covers";
        backend.settings.viewMode = mode;
    }
    function filterByTag(name) {
        const wanted = "tag:\"" + name + "\"";
        shelf.query = shelf.query === wanted ? "" : wanted;
    }
    function nudge(across, down) {
        if (!covers)
            down > 0 ? list.incrementCurrentIndex() : down < 0 ? list.decrementCurrentIndex() : undefined;
        else if (down !== 0)
            down > 0 ? grid.moveCurrentIndexDown() : grid.moveCurrentIndexUp();
        else
            (across > 0) !== win.rightToLeft ? grid.moveCurrentIndexRight() : grid.moveCurrentIndexLeft();
    }

    Connections {
        target: pane.shelf
        property real gridY: 0
        property real listY: 0
        property int row: 0
        function onModelAboutToBeReset() {
            row = pane.view.currentIndex;
            gridY = grid.contentY;
            listY = list.contentY;
            pane.keptPath = pane.selectedPath;
        }
        function onModelReset() {
            pane.tick++;
            const found = pane.shelf.rowOf(pane.keptPath);
            const gone = found < 0 && pane.keptPath !== "" && !pane.shelf.details(pane.keptPath).path;
            grid.currentIndex = list.currentIndex = Math.min(pane.shelf.count - 1, gone ? row : Math.max(0, found));
            grid.contentY = Math.max(0, Math.min(gridY, grid.contentHeight - grid.height));
            list.contentY = Math.max(0, Math.min(listY, list.contentHeight - list.height));
        }
        function onFilterChanged() {
            grid.contentY = 0;
            list.contentY = 0;
            if (!pane.shelf.inText)
                pane.coversAnyway = false;
        }
    }

    component Cover: Item {
        id: cover
        property string path: ""
        property string stamp: ""
        property string title: ""
        property bool locked: false
        property bool broken: false

        Rectangle {
            anchors.fill: parent
            color: theme.raised
            visible: picture.status !== Image.Ready
            Label {
                anchors.fill: parent
                anchors.margins: 10
                text: cover.title
                wrapMode: Text.Wrap
                elide: Text.ElideRight
                verticalAlignment: Text.AlignVCenter
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: 12
                opacity: 0.6
                visible: cover.width > 60
            }
        }
        Rectangle {
            anchors.fill: parent
            color: "white"
            visible: picture.status === Image.Ready
        }
        Image {
            id: picture
            anchors.fill: parent
            asynchronous: true
            readonly property real tall: implicitHeight / Math.max(1, implicitWidth)
            objectName: "cover " + cover.path.split("/").pop()
            fillMode: tall > 1.15 && tall < 1.6 ? Image.PreserveAspectCrop : Image.PreserveAspectFit
            verticalAlignment: fillMode === Image.PreserveAspectCrop ? Image.AlignTop : Image.AlignVCenter
            mipmap: true
            source: cover.path === "" || cover.locked || cover.broken ? "" : "image://cover/" + cover.stamp + "/" + encodeURIComponent(cover.path)
        }
        Rectangle {
            anchors.fill: parent
            color: "transparent"
            border.color: theme.line
        }
    }

    component TagRow: Row {
        id: tagRow
        property var tags: []
        property real room: 0
        readonly property int shown: room > 220 ? 3 : room > 130 ? 2 : 1
        spacing: 4
        Repeater {
            model: tagRow.tags.slice(0, tagRow.shown)
            delegate: TagPill {
                required property string modelData
                small: true
                name: modelData
                widest: (tagRow.room - 26) / Math.min(tagRow.shown, tagRow.tags.length)
                onClicked: pane.filterByTag(modelData)
            }
        }
        Label {
            visible: tagRow.tags.length > tagRow.shown
            height: 17
            leftPadding: 4
            rightPadding: 4
            verticalAlignment: Text.AlignVCenter
            text: "+" + (tagRow.tags.length - tagRow.shown)
            font.pixelSize: 10
            background: Rectangle {
                radius: Math.min(4, theme.radius)
                color: theme.background
            }
        }
    }

    component PaperMenu: Menu {
        id: choices
        property var paper: ({})
        property int row: 0
        function showFor(at) {
            row = at;
            paper = pane.shelf.at(at);
            popup();
        }
        MenuItem {
            text: qsTr("Open")
            onTriggered: pane.openRow(choices.row)
        }
        MenuItem {
            text: qsTr("Open beside")
            onTriggered: backend.tabs.openBeside(choices.paper.path)
        }
        MenuItem {
            text: qsTr("Edit the details")
            onTriggered: win.editDetails(choices.paper.path)
        }
        MenuItem {
            text: qsTr("Tags")
            onTriggered: win.editTags(choices.paper.path)
        }
        MenuItem {
            text: qsTr("Citation")
            onTriggered: win.editCitation(choices.paper.path)
        }
        MenuItem {
            text: qsTr("Rename the file")
            onTriggered: win.run("rename")
        }
        MenuItem {
            text: qsTr("Show in the file manager")
            onTriggered: backend.showInFiles(choices.paper.path)
        }
        MenuItem {
            text: qsTr("Copy the path")
            onTriggered: backend.copy(choices.paper.path)
        }
        MenuItem {
            text: qsTr("Move to the trash")
            onTriggered: win.trash(choices.paper.path)
        }
    }
    PaperMenu {
        id: paperMenu
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 12
            spacing: 6

            Field {
                id: search
                objectName: "search"
                Layout.fillWidth: true
                Layout.maximumWidth: 560
                hint: qsTr("Search titles, authors and the text inside")
                text: pane.shelf.query
                onTextEdited: pane.shelf.query = text
                Keys.onEscapePressed: {
                    if (text !== "")
                        pane.shelf.query = "";
                    else
                        pane.focusList();
                }
                Keys.onDownPressed: pane.focusList()
                onAccepted: {
                    pane.focusList();
                    pane.openSelected();
                }
                ToolTip.visible: activeFocus && text === ""
                ToolTip.delay: 900
                ToolTip.text: qsTr("Narrow it with author: title: year:>2010 pages:<20 size:>5M folder: tag: text: is:locked")
            }
            BusyIndicator {
                visible: pane.shelf.searching
                running: visible
                implicitWidth: 24
                implicitHeight: 24
                padding: 0
            }
            Item {
                Layout.fillWidth: true
            }
            Label {
                objectName: "tally"
                text: qsTr("%Ln papers", "", pane.shelf.count)
                font.pixelSize: 12
                opacity: 0.6
                visible: pane.width > 560
            }
            Btn {
                text: pane.orders[backend.settings.sortOrder]
                tip: qsTr("Sort by")
                onClicked: sortMenu.popup(this, 0, height)
                Menu {
                    id: sortMenu
                    Repeater {
                        model: Object.keys(pane.orders)
                        delegate: MenuItem {
                            required property string modelData
                            text: pane.orders[modelData]
                            checkable: true
                            checked: backend.settings.sortOrder === modelData
                            onTriggered: backend.settings.sortOrder = modelData
                        }
                    }
                }
            }
            IconBtn {
                glyph: backend.settings.sortDescending ? "down" : "up"
                tip: backend.settings.sortDescending ? qsTr("Descending") : qsTr("Ascending")
                onClicked: backend.settings.sortDescending = !backend.settings.sortDescending
            }
            IconBtn {
                glyph: "quote"
                tip: qsTr("Bibliography of these papers")
                onClicked: win.run("viewBibliography")
            }
            IconBtn {
                glyph: "copies"
                tip: qsTr("Find duplicates")
                onClicked: win.run("duplicates")
            }
            IconBtn {
                glyph: "rename"
                tip: qsTr("Rename these papers")
                onClicked: win.run("renameListed")
            }
            IconBtn {
                glyph: "grid"
                chosen: pane.covers
                tip: qsTr("Covers")
                onClicked: pane.show("covers")
            }
            IconBtn {
                glyph: "list"
                chosen: !pane.covers
                tip: qsTr("List")
                onClicked: pane.show("list")
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            GridView {
                id: grid
                objectName: "grid"
                readonly property int columns: Math.max(1, Math.floor(width / (backend.settings.coverWidth + 20)))
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                visible: pane.covers
                clip: true
                reuseItems: true
                keyNavigationEnabled: true
                boundsBehavior: Flickable.StopAtBounds
                cellWidth: Math.floor(width / columns)
                cellHeight: Math.round((cellWidth - 20) * 1.32) + 58
                cacheBuffer: 600
                model: pane.covers ? pane.shelf : null
                highlightMoveDuration: 0
                ScrollBar.vertical: ScrollBar {}

                delegate: Item {
                    id: cell
                    required property int index
                    required property string path
                    required property string title
                    required property string author
                    required property int year
                    required property int page
                    required property int pages
                    required property int hitPage
                    required property bool locked
                    required property bool unreadable
                    required property string stamp
                    required property string snippet
                    required property var tags
                    width: GridView.view.cellWidth
                    height: GridView.view.cellHeight

                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 3
                        radius: Math.min(8, theme.radius)
                        color: cell.GridView.isCurrentItem ? theme.accent : theme.foreground
                        opacity: cell.GridView.isCurrentItem ? 0.18 : hover.hovered ? 0.06 : 0
                    }
                    Cover {
                        id: picture
                        anchors {
                            left: parent.left
                            right: parent.right
                            top: parent.top
                            margins: 10
                        }
                        height: Math.round(width * 1.32)
                        path: cell.path
                        stamp: cell.stamp
                        title: cell.title
                        locked: cell.locked
                        broken: cell.unreadable
                    }
                    Rectangle {
                        anchors {
                            left: picture.left
                            bottom: picture.bottom
                        }
                        width: picture.width * (cell.pages > 0 ? cell.page / cell.pages : 0)
                        height: 3
                        color: theme.accent
                        visible: cell.page > 1
                    }
                    Rectangle {
                        anchors {
                            right: picture.right
                            top: picture.top
                            margins: 6
                        }
                        visible: cell.hitPage > 0
                        width: hitLabel.implicitWidth + 10
                        height: 20
                        radius: Math.min(4, theme.radius)
                        color: theme.accent
                        Label {
                            id: hitLabel
                            anchors.centerIn: parent
                            text: qsTr("p. %1").arg(cell.hitPage)
                            font.pixelSize: 11
                            color: theme.accentForeground
                        }
                    }
                    TagRow {
                        anchors {
                            left: picture.left
                            bottom: picture.bottom
                            margins: 5
                        }
                        room: picture.width - 10
                        tags: cell.tags
                    }
                    Column {
                        anchors {
                            left: picture.left
                            right: picture.right
                            top: picture.bottom
                            topMargin: 5
                        }
                        Label {
                            width: parent.width
                            text: cell.title
                            font.pixelSize: 12
                            elide: Text.ElideRight
                            maximumLineCount: 2
                            wrapMode: Text.Wrap
                            lineHeight: 0.95
                        }
                        Label {
                            objectName: "why " + cell.path.split("/").pop()
                            width: parent.width
                            text: cell.locked ? qsTr("Needs a password") : cell.unreadable ? backend.whyUnreadable(cell.path) : cell.author + (cell.year > 0 ? (cell.author !== "" ? " · " : "") + cell.year : "")
                            font.pixelSize: 11
                            opacity: 0.55
                            elide: Text.ElideRight
                        }
                    }
                    HoverHandler {
                        id: hover
                    }
                    TapHandler {
                        onTapped: {
                            grid.currentIndex = cell.index;
                            grid.forceActiveFocus();
                        }
                        onDoubleTapped: pane.openRow(cell.index)
                    }
                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        onTapped: {
                            grid.currentIndex = cell.index;
                            paperMenu.showFor(cell.index);
                        }
                    }
                    ToolTip.visible: hover.hovered && cell.snippet !== ""
                    ToolTip.delay: 400
                    ToolTip.text: cell.snippet.replace(/[\u0002\u0003]/g, "")
                }
            }

            ListView {
                id: list
                objectName: "list"
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                visible: !pane.covers
                clip: true
                reuseItems: true
                keyNavigationEnabled: true
                boundsBehavior: Flickable.StopAtBounds
                cacheBuffer: 400
                model: pane.covers ? null : pane.shelf
                highlightMoveDuration: 0
                ScrollBar.vertical: ScrollBar {}
                section.property: backend.settings.sortOrder === "folder" ? "folder" : ""
                section.delegate: Label {
                    required property string section
                    width: ListView.view.width
                    topPadding: 12
                    bottomPadding: 4
                    leftPadding: 8
                    text: backend.shortPath(section)
                    font.pixelSize: 11
                    font.bold: true
                    opacity: 0.55
                    elide: Text.ElideMiddle
                }

                delegate: Item {
                    id: row
                    required property int index
                    required property string path
                    required property string title
                    required property string author
                    required property string fileName
                    required property int year
                    required property int page
                    required property int pages
                    required property var size
                    required property int hitPage
                    required property bool locked
                    required property bool unreadable
                    required property string stamp
                    required property string snippet
                    required property var tags
                    width: ListView.view.width
                    height: snippet !== "" ? 68 : 48

                    Rectangle {
                        anchors.fill: parent
                        anchors.topMargin: 1
                        anchors.bottomMargin: 1
                        radius: Math.min(4, theme.radius)
                        color: row.ListView.isCurrentItem ? theme.accent : theme.foreground
                        opacity: row.ListView.isCurrentItem ? 0.18 : rowHover.hovered ? 0.06 : 0
                    }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 12
                        spacing: 12
                        Cover {
                            Layout.preferredWidth: 28
                            Layout.preferredHeight: 38
                            path: row.path
                            stamp: row.stamp
                            title: ""
                            locked: row.locked
                            broken: row.unreadable
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Label {
                                Layout.fillWidth: true
                                text: row.title
                                elide: Text.ElideRight
                                font.pixelSize: 13
                            }
                            Label {
                                Layout.fillWidth: true
                                text: row.locked ? qsTr("Needs a password") : row.unreadable ? backend.whyUnreadable(row.path) : row.author !== "" ? row.author : row.fileName
                                elide: Text.ElideRight
                                font.pixelSize: 11
                                opacity: 0.6
                            }
                            Label {
                                Layout.fillWidth: true
                                objectName: "passage" + row.index
                                visible: row.snippet !== ""
                                textFormat: Text.StyledText
                                text: qsTr("p. %1").arg(row.hitPage) + "  " + win.markedSnippet(row.snippet)
                                elide: Text.ElideRight
                                font.pixelSize: 11
                                opacity: 0.85
                            }
                        }
                        TagRow {
                            room: pane.width * 0.24
                            tags: row.tags
                            visible: pane.width > 700 && tags.length > 0
                        }
                        Label {
                            Layout.preferredWidth: 44
                            text: row.year > 0 ? row.year : ""
                            font.pixelSize: 12
                            opacity: 0.6
                            visible: pane.width > 520
                        }
                        Label {
                            Layout.preferredWidth: 76
                            text: row.page > 1 ? row.page + " / " + row.pages : row.pages > 0 ? row.pages : ""
                            font.pixelSize: 12
                            opacity: 0.6
                            horizontalAlignment: Text.AlignRight
                            visible: pane.width > 600
                        }
                        Label {
                            Layout.preferredWidth: 64
                            text: win.size(row.size)
                            font.pixelSize: 12
                            opacity: 0.6
                            horizontalAlignment: Text.AlignRight
                            visible: pane.width > 700
                        }
                    }
                    HoverHandler {
                        id: rowHover
                    }
                    TapHandler {
                        onTapped: {
                            list.currentIndex = row.index;
                            list.forceActiveFocus();
                        }
                        onDoubleTapped: pane.openRow(row.index)
                    }
                    TapHandler {
                        acceptedButtons: Qt.RightButton
                        onTapped: {
                            list.currentIndex = row.index;
                            paperMenu.showFor(row.index);
                        }
                    }
                }
            }

            ColumnLayout {
                id: empty
                objectName: "empty"
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 420)
                visible: backend.loaded && pane.shelf.count === 0
                spacing: 14
                readonly property bool fresh: pane.shelf.total === 0
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    font.pixelSize: 18
                    text: !empty.fresh ? qsTr("Nothing matches") : backend.stage !== "" ? qsTr("Looking for papers") : backend.settings.sources.length > 0 ? qsTr("No PDFs in these folders") : qsTr("Your library is empty")
                }
                Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    opacity: 0.65
                    font.pixelSize: 13
                    visible: empty.fresh && backend.stage === ""
                    text: qsTr("Add the folders where you keep your PDFs. PaperShelf reads them where they are and changes no file until you ask. You can also drop folders or papers here.")
                }
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 8
                    Btn {
                        visible: empty.fresh
                        primary: true
                        text: qsTr("Add a folder")
                        onClicked: backend.pickFolder()
                    }
                    Btn {
                        visible: empty.fresh
                        text: qsTr("Open a PDF")
                        onClicked: backend.pickFile()
                    }
                    Btn {
                        visible: !empty.fresh
                        text: qsTr("Clear the search")
                        onClicked: pane.shelf.clear()
                    }
                }
            }
        }
    }
}
