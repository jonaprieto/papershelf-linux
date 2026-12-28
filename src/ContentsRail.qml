import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window

Rectangle {
    id: rail
    property var doc: null
    readonly property bool ready: doc !== null && doc.ready
    readonly property string mode: backend.settings.contentsMode
    signal pageChosen(int page)
    signal leave

    color: theme.background

    function find() {
        backend.settings.contentsMode = "find";
        backend.settings.contentsShown = true;
        Qt.callLater(() => {
            findField.forceActiveFocus();
            findField.selectAll();
        });
    }

    function endFind() {
        doc.find("");
        backend.settings.contentsShown = false;
        leave();
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.rightMargin: 1
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 6
            spacing: 2
            Repeater {
                model: [
                    {
                        id: "outline",
                        glyph: "contents",
                        tip: qsTr("Outline")
                    },
                    {
                        id: "pages",
                        glyph: "grid",
                        tip: qsTr("Pages")
                    },
                    {
                        id: "bookmarks",
                        glyph: "bookmark",
                        tip: qsTr("Bookmarks")
                    },
                    {
                        id: "find",
                        glyph: "search",
                        tip: qsTr("Find")
                    }
                ]
                delegate: IconBtn {
                    required property var modelData
                    glyph: modelData.glyph
                    tip: modelData.tip
                    chosen: rail.mode === modelData.id
                    onClicked: modelData.id === "find" ? rail.find() : backend.settings.contentsMode = modelData.id
                }
            }
            Item {
                Layout.fillWidth: true
            }
        }

        ListView {
            id: outline
            readonly property int here: rail.ready ? rail.doc.outline.reduce((best, entry, index) => entry.page >= 0 && entry.page <= rail.doc.page ? index : best, -1) : -1
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: rail.mode === "outline"
            clip: true
            reuseItems: true
            boundsBehavior: Flickable.StopAtBounds
            model: rail.ready ? rail.doc.outline : []
            onHereChanged: if (here >= 0 && visible)
                positionViewAtIndex(here, ListView.Contain)
            ScrollBar.vertical: ScrollBar {}
            delegate: AbstractButton {
                id: entry
                required property int index
                required property var modelData
                width: ListView.view.width
                height: 28
                focusPolicy: Qt.NoFocus
                Accessible.name: modelData.title
                onClicked: rail.pageChosen(modelData.page)
                background: RowBack {
                    radius: 0
                    current: entry.index === outline.here
                    hovered: entry.hovered
                }
                contentItem: RowLayout {
                    Label {
                        Layout.fillWidth: true
                        Layout.leftMargin: 6 + Math.min(entry.modelData.level, 6) * 12
                        text: entry.modelData.title
                        elide: Text.ElideRight
                        font.pixelSize: Look.text
                        font.bold: entry.modelData.level === 0
                    }
                    Label {
                        Layout.rightMargin: 8
                        text: entry.modelData.page >= 0 ? entry.modelData.label : ""
                        font.pixelSize: Look.small
                        opacity: Look.faint
                    }
                }
            }
            Label {
                anchors.centerIn: parent
                width: parent.width - 32
                visible: rail.ready && outline.count === 0
                text: qsTr("This paper has no outline.")
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                opacity: Look.muted
                font.pixelSize: Look.text
            }
        }

        ListView {
            id: pages
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: rail.mode === "pages"
            clip: true
            reuseItems: true
            boundsBehavior: Flickable.StopAtBounds
            model: rail.mode === "pages" && rail.ready ? rail.doc.pageCount : 0
            currentIndex: rail.ready ? rail.doc.page : -1
            highlightMoveDuration: 0
            ScrollBar.vertical: ScrollBar {}
            delegate: Item {
                id: thumb
                required property int index
                readonly property size points: rail.doc.pageSize(index)
                readonly property real wide: Math.min(ListView.view.width - 48, 180)
                width: ListView.view.width
                height: wide * points.height / points.width + 30
                Rectangle {
                    id: sheet
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 6
                    width: thumb.wide
                    height: thumb.height - 30
                    color: win.pageColour
                    Image {
                        anchors.fill: parent
                        asynchronous: true
                        source: rail.ready && rail.doc.revision > 0 ? rail.doc.pageSource(thumb.index, Math.min(0.39, thumb.wide * Screen.devicePixelRatio / thumb.points.width), backend.settings.pageColour) : ""
                    }
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -2
                        color: "transparent"
                        border.width: thumb.ListView.isCurrentItem ? 2 : 1
                        border.color: thumb.ListView.isCurrentItem ? theme.accent : theme.line
                    }
                }
                Label {
                    anchors {
                        top: sheet.bottom
                        topMargin: 4
                        horizontalCenter: parent.horizontalCenter
                    }
                    text: rail.doc.pageLabel(thumb.index)
                    font.pixelSize: Look.small
                    opacity: Look.muted
                }
                TapHandler {
                    onTapped: rail.pageChosen(thumb.index)
                }
            }
        }

        ListView {
            id: marks
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: rail.mode === "bookmarks"
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: backend.bookmarks.all
            delegate: Item {
                id: mark
                required property var modelData
                property bool editing: false
                width: ListView.view.width
                height: 34
                Rectangle {
                    anchors.fill: parent
                    color: theme.foreground
                    opacity: markHover.hovered ? 0.07 : 0
                }
                HoverHandler {
                    id: markHover
                }
                TapHandler {
                    onTapped: rail.pageChosen(mark.modelData.page)
                    onDoubleTapped: mark.editing = true
                }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 4
                    Label {
                        Layout.fillWidth: true
                        visible: !mark.editing
                        text: mark.modelData.label
                        elide: Text.ElideRight
                        font.pixelSize: Look.text
                    }
                    Field {
                        Layout.fillWidth: true
                        visible: mark.editing
                        implicitHeight: 26
                        text: mark.modelData.label
                        onVisibleChanged: if (visible) {
                            forceActiveFocus();
                            selectAll();
                        }
                        onAccepted: {
                            mark.editing = false;
                            backend.bookmarks.rename(mark.modelData.id, text);
                        }
                        Keys.onEscapePressed: mark.editing = false
                    }
                    Label {
                        text: rail.ready ? rail.doc.pageLabel(mark.modelData.page) : ""
                        font.pixelSize: Look.small
                        opacity: Look.faint
                    }
                    IconBtn {
                        glyph: "close"
                        size: 12
                        implicitWidth: 24
                        implicitHeight: 24
                        visible: markHover.hovered
                        tip: qsTr("Remove the bookmark")
                        onClicked: backend.bookmarks.remove(mark.modelData.id)
                    }
                }
            }
            Label {
                anchors.centerIn: parent
                width: parent.width - 32
                visible: marks.count === 0
                text: qsTr("No bookmarks yet. %1 adds one here.").arg(backend.commands.keysOf("toggleBookmark"))
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                opacity: Look.muted
                font.pixelSize: Look.text
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: rail.mode === "find"
            spacing: 4
            Field {
                id: findField
                objectName: "findField"
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                hint: qsTr("Find in this paper")
                text: rail.doc ? rail.doc.findText : ""
                onTextEdited: typing.restart()
                Timer {
                    id: typing
                    interval: 120
                    onTriggered: if (rail.ready)
                        rail.doc.find(findField.text)
                }
                Keys.onReturnPressed: event => {
                    if (rail.ready && typing.running) {
                        typing.stop();
                        rail.doc.find(text);
                    } else if (rail.ready && event.modifiers & Qt.ShiftModifier) {
                        rail.doc.stepHit(-1);
                    }
                    hits.forceActiveFocus();
                }
                Keys.onDownPressed: rail.doc.stepHit(1)
                Keys.onUpPressed: rail.doc.stepHit(-1)
                Keys.onEscapePressed: rail.endFind()
            }
            RowLayout {
                Layout.leftMargin: 10
                Layout.rightMargin: 6
                Label {
                    Layout.fillWidth: true
                    objectName: "findTally"
                    font.pixelSize: Look.small
                    opacity: Look.muted
                    text: !rail.ready || rail.doc.findText === "" ? "" : rail.doc.hits.length > 0 ? qsTr("%1 of %2").arg(rail.doc.hit + 1).arg(rail.doc.hits.length) : rail.doc.finding ? qsTr("Looking") : qsTr("Not found")
                }
                IconBtn {
                    glyph: "up"
                    size: 14
                    implicitWidth: 26
                    implicitHeight: 26
                    tip: qsTr("Previous match")
                    onClicked: rail.doc.stepHit(-1)
                }
                IconBtn {
                    glyph: "down"
                    size: 14
                    implicitWidth: 26
                    implicitHeight: 26
                    tip: qsTr("Next match")
                    onClicked: rail.doc.stepHit(1)
                }
            }
            ListView {
                id: hits
                objectName: "hits"
                readonly property var ways: ({
                        [Qt.Key_J]: 1,
                        [Qt.Key_Down]: 1,
                        [Qt.Key_Return]: 1,
                        [Qt.Key_K]: -1,
                        [Qt.Key_Up]: -1
                    })
                Keys.onShortcutOverride: event => event.accepted = event.modifiers === Qt.NoModifier && ways[event.key] !== undefined || event.key === Qt.Key_Escape
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Escape)
                        rail.endFind();
                    else if (ways[event.key] !== undefined)
                        rail.doc.stepHit(event.modifiers & Qt.ShiftModifier ? -1 : ways[event.key]);
                    else
                        return;
                    event.accepted = true;
                }
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                reuseItems: true
                boundsBehavior: Flickable.StopAtBounds
                model: rail.ready ? rail.doc.hits : []
                currentIndex: rail.ready ? rail.doc.hit : -1
                highlightMoveDuration: 0
                ScrollBar.vertical: ScrollBar {}
                delegate: AbstractButton {
                    id: hit
                    required property int index
                    required property var modelData
                    width: ListView.view.width
                    height: 46
                    focusPolicy: Qt.NoFocus
                    onClicked: rail.doc.goToHit(index)
                    background: RowBack {
                        radius: 0
                        current: hit.ListView.isCurrentItem
                        hovered: hit.hovered
                    }
                    contentItem: RowLayout {
                        Label {
                            Layout.fillWidth: true
                            Layout.leftMargin: 6
                            text: hit.modelData.snippet
                            font.pixelSize: Look.small
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                        Label {
                            Layout.rightMargin: 6
                            text: hit.modelData.label
                            font.pixelSize: Look.small
                            opacity: Look.faint
                        }
                    }
                }
            }
        }
    }
    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: theme.line
    }
}
