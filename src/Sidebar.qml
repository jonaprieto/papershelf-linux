import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: sidebar
    readonly property var shelf: backend.shelf
    signal chosen
    signal tagChosen(string name)

    color: theme.sunken

    component Entry: AbstractButton {
        id: entry
        property string glyph: ""
        property int tally: 0
        property int depth: 0
        property bool current: false
        property bool folds: false
        property bool open: false
        property bool lost: false
        signal fold

        width: ListView.view ? ListView.view.width : parent.width
        implicitHeight: 30
        focusPolicy: Qt.NoFocus
        Accessible.name: text
        background: Rectangle {
            radius: Math.min(4, theme.radius)
            color: entry.current ? theme.accent : theme.foreground
            opacity: entry.current ? 0.18 : entry.hovered ? 0.07 : 0
        }
        contentItem: RowLayout {
            spacing: 6
            Item {
                Layout.leftMargin: 4 + entry.depth * 12
                Layout.preferredWidth: 16
                Layout.preferredHeight: 16
                Glyph {
                    anchors.centerIn: parent
                    visible: entry.folds
                    name: "chevron"
                    width: 12
                    height: 12
                    rotation: entry.open ? 90 : Qt.application.layoutDirection === Qt.RightToLeft ? 180 : 0
                    opacity: 0.6
                }
                Glyph {
                    anchors.centerIn: parent
                    visible: !entry.folds
                    name: entry.glyph
                    width: 16
                    height: 16
                    color: entry.current ? theme.accent : theme.foreground
                    opacity: entry.current ? 1 : 0.7
                }
                TapHandler {
                    enabled: entry.folds
                    onTapped: entry.fold()
                }
            }
            Label {
                Layout.fillWidth: true
                text: entry.text
                elide: Text.ElideRight
                font.pixelSize: 13
                opacity: entry.lost ? 0.5 : 1
            }
            Glyph {
                visible: entry.lost
                name: "alert"
                Layout.preferredWidth: 14
                Layout.preferredHeight: 14
                color: theme.colors.orange || theme.accent
            }
            Label {
                Layout.rightMargin: 6
                text: entry.tally.toLocaleString(Qt.locale(), 'f', 0)
                visible: entry.tally > 0
                font.pixelSize: 11
                opacity: 0.55
            }
        }
    }

    component Heading: Label {
        font.pixelSize: 11
        font.bold: true
        opacity: 0.55
        elide: Text.ElideRight
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 2

        Repeater {
            model: [
                {
                    id: "all",
                    text: qsTr("All papers"),
                    glyph: "book"
                },
                {
                    id: "reading",
                    text: qsTr("Reading now"),
                    glyph: "bookmark"
                },
                {
                    id: "recent",
                    text: qsTr("Recently added"),
                    glyph: "clock"
                },
                {
                    id: "problems",
                    text: qsTr("Can't be read"),
                    glyph: "alert"
                }
            ]
            delegate: Entry {
                required property var modelData
                Layout.fillWidth: true
                visible: modelData.id !== "problems" || tally > 0
                text: modelData.text
                glyph: modelData.glyph
                tally: sidebar.shelf.counts[modelData.id] || 0
                current: backend.currentIndex < 0 && sidebar.shelf.view === modelData.id && sidebar.shelf.folder === ""
                onClicked: {
                    sidebar.shelf.view = modelData.id;
                    sidebar.chosen();
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 10
            Heading {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                text: qsTr("Folders")
            }
            IconBtn {
                glyph: "plus"
                size: 14
                implicitWidth: 26
                implicitHeight: 26
                tip: qsTr("Add a folder")
                onClicked: backend.pickFolder()
            }
        }

        ListView {
            id: folders
            objectName: "folders"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            reuseItems: true
            boundsBehavior: Flickable.StopAtBounds
            model: sidebar.shelf.folders
            ScrollBar.vertical: ScrollBar {}
            delegate: Entry {
                id: folder
                required property var modelData
                text: modelData.name
                glyph: "folder"
                depth: modelData.depth
                tally: modelData.count
                folds: modelData.children
                open: modelData.open
                lost: modelData.missing
                current: backend.currentIndex < 0 && sidebar.shelf.folder === modelData.path
                onClicked: {
                    sidebar.shelf.folder = modelData.path;
                    sidebar.chosen();
                }
                onFold: sidebar.shelf.toggleFolder(modelData.path)
                ToolTip.visible: hovered
                ToolTip.delay: 700
                ToolTip.text: modelData.missing ? qsTr("%1 can't be reached. Its papers are kept until it is back.").arg(backend.shortPath(modelData.path)) : backend.shortPath(modelData.path)
                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: folderMenu.showFor(folder.modelData)
                }
            }

            Menu {
                id: folderMenu
                property var folder: null
                function showFor(entry) {
                    folder = entry;
                    popup();
                }
                MenuItem {
                    text: qsTr("Show in the file manager")
                    onTriggered: backend.showInFiles(folderMenu.folder.path)
                }
                MenuItem {
                    text: qsTr("Remove from the library")
                    enabled: folderMenu.folder !== null && folderMenu.folder.root
                    onTriggered: backend.removeSource(folderMenu.folder.path)
                }
            }
        }

        Heading {
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.topMargin: 6
            visible: tagCloud.visible
            text: qsTr("Tags")
        }
        Flickable {
            id: tagCloud
            objectName: "tagCloud"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, sidebar.height * 0.35)
            Layout.margins: 4
            visible: sidebar.shelf.tags.length > 0
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentHeight: cloud.implicitHeight
            ScrollBar.vertical: ScrollBar {}
            Flow {
                id: cloud
                width: tagCloud.width
                spacing: 4
                Repeater {
                    model: sidebar.shelf.tags
                    delegate: TagPill {
                        id: tag
                        required property var modelData
                        name: modelData.name
                        tally: modelData.count
                        widest: cloud.width
                        chosen: sidebar.shelf.query === "tag:\"" + name + "\""
                        onClicked: {
                            sidebar.tagChosen(name);
                            sidebar.chosen();
                        }
                        TapHandler {
                            acceptedButtons: Qt.RightButton
                            onTapped: {
                                tagMenu.tag = tag.modelData;
                                tagMenu.popup();
                            }
                        }
                    }
                }
            }
            Menu {
                id: tagMenu
                property var tag: ({
                        name: "",
                        count: 0
                    })
                MenuItem {
                    text: qsTr("Rename")
                    onTriggered: renaming.edit(tagMenu.tag.name)
                }
                MenuItem {
                    text: qsTr("Delete")
                    onTriggered: {
                        const name = tagMenu.tag.name;
                        win.confirm(qsTr("Delete the tag “%1”? %Ln papers lose it. The papers stay.", "", tagMenu.tag.count).arg(name), qsTr("Delete"), () => backend.deleteTag(name));
                    }
                }
            }
        }
        Field {
            id: renaming
            objectName: "renameTag"
            property string from: ""
            function edit(name) {
                from = name;
                text = name;
                forceActiveFocus();
                selectAll();
            }
            Layout.fillWidth: true
            visible: from !== ""
            hint: qsTr("New name for the tag")
            onAccepted: {
                backend.renameTag(from, text);
                from = "";
                sidebar.chosen();
            }
            onActiveFocusChanged: if (!activeFocus)
                from = ""
            Keys.onEscapePressed: {
                from = "";
                sidebar.chosen();
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: 6
            visible: backend.stage !== ""
            spacing: 4
            Label {
                Layout.fillWidth: true
                font.pixelSize: 11
                opacity: 0.7
                elide: Text.ElideRight
                text: backend.stage === "scan" ? qsTr("Reading the folders") : backend.stage === "read" ? qsTr("Reading papers: %1 of %2").arg(backend.stageDone).arg(backend.stageTotal) : qsTr("Reading text for search: %1 of %2").arg(backend.stageDone).arg(backend.stageTotal)
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 3
                visible: backend.stageTotal > 0
                color: theme.line
                Rectangle {
                    height: parent.height
                    width: parent.width * (backend.stageTotal > 0 ? backend.stageDone / backend.stageTotal : 0)
                    color: theme.accent
                }
            }
        }
    }
}
