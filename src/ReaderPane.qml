import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Window

Item {
    id: pane
    property bool presenting: false
    property string armed: ""
    readonly property var docs: backend.tabs.panes
    readonly property bool split: docs.length > 1
    readonly property PageView active: split && backend.tabs.pane === 1 ? secondView : firstView
    readonly property var doc: active.doc
    readonly property bool ready: doc !== null && doc.ready
    readonly property bool contents: backend.settings.contentsShown && !presenting
    readonly property bool notes: backend.settings.notesShown && !presenting
    readonly property real room: Math.max(0, width - contentsPane.width - notesPane.width)
    readonly property alias notesRail: notesPane
    readonly property alias contentsRail: contentsPane
    readonly property var armedStyle: ready ? doc.styles.find(style => style.id === armed) : undefined

    function pick(doc) {
        const index = backend.tabs.all.indexOf(doc);
        if (index >= 0 && backend.tabs.currentIndex >= 0)
            backend.tabs.currentIndex = index;
    }
    function paneAt(x) {
        return split && (x > secondView.x) !== win.rightToLeft ? 1 : 0;
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            visible: !pane.presenting
            color: theme.background

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                spacing: 2

                IconBtn {
                    glyph: "contents"
                    chosen: pane.contents
                    tip: qsTr("Contents")
                    onClicked: win.run("toggleContents")
                }
                IconBtn {
                    glyph: "search"
                    tip: qsTr("Find in this paper")
                    onClicked: win.run("findInDocument")
                }
                Item {
                    Layout.preferredWidth: 6
                }
                Field {
                    id: pageField
                    objectName: "pageField"
                    Layout.preferredWidth: 58
                    implicitHeight: 28
                    horizontalAlignment: Text.AlignHCenter
                    enabled: pane.ready
                    text: pane.ready ? pane.doc.pageLabel(pane.doc.page) : ""
                    onAccepted: {
                        const page = pane.doc.pageForLabel(text);
                        if (page >= 0)
                            pane.active.goToPage(page, true);
                        else
                            win.say(qsTr("There is no page %1.").arg(text));
                        text = Qt.binding(() => pane.ready ? pane.doc.pageLabel(pane.doc.page) : "");
                        pane.active.focusPages();
                    }
                    Keys.onEscapePressed: {
                        text = Qt.binding(() => pane.ready ? pane.doc.pageLabel(pane.doc.page) : "");
                        pane.active.focusPages();
                    }
                    onActiveFocusChanged: if (activeFocus)
                        selectAll()
                }
                Label {
                    text: pane.ready ? qsTr("of %1").arg(pane.doc.pageCount) : ""
                    font.pixelSize: Look.text
                    opacity: Look.muted
                    Layout.leftMargin: 4
                }
                Item {
                    Layout.fillWidth: true
                }

                IconBtn {
                    glyph: "minus"
                    tip: qsTr("Zoom out")
                    onClicked: pane.active.zoom(1 / 1.15)
                }
                Label {
                    Layout.preferredWidth: 42
                    horizontalAlignment: Text.AlignHCenter
                    text: qsTr("%1%").arg(Math.round(pane.active.ratio * 7200 / 96))
                    font.pixelSize: Look.text
                    opacity: Look.soft
                    visible: pane.width > 620
                }
                IconBtn {
                    glyph: "plus"
                    tip: qsTr("Zoom in")
                    onClicked: pane.active.zoom(1.15)
                }
                IconBtn {
                    glyph: "width"
                    chosen: pane.active.mode === "width"
                    tip: qsTr("Fit the width")
                    onClicked: pane.active.fit("width")
                }
                IconBtn {
                    glyph: "page"
                    chosen: pane.active.mode === "page"
                    tip: qsTr("Fit the page")
                    onClicked: pane.active.fit("page")
                }
                IconBtn {
                    glyph: "colour"
                    tip: qsTr("Page colour")
                    chosen: backend.settings.pageColour !== "normal"
                    onClicked: colourMenu.popup(this, 0, height)
                    Menu {
                        id: colourMenu
                        Repeater {
                            model: [
                                {
                                    id: "normal",
                                    text: qsTr("Normal")
                                },
                                {
                                    id: "sepia",
                                    text: qsTr("Sepia")
                                },
                                {
                                    id: "tint",
                                    text: qsTr("Dark tint")
                                },
                                {
                                    id: "night",
                                    text: qsTr("White on black")
                                }
                            ]
                            delegate: MenuItem {
                                required property var modelData
                                text: modelData.text
                                checkable: true
                                checked: backend.settings.pageColour === modelData.id
                                onTriggered: backend.settings.pageColour = modelData.id
                            }
                        }
                    }
                }
                Item {
                    Layout.fillWidth: true
                }

                BusyIndicator {
                    visible: pane.ready && pane.doc.saving
                    running: visible
                    implicitWidth: 22
                    implicitHeight: 22
                    padding: 0
                }
                IconBtn {
                    glyph: "undo"
                    enabled: pane.ready && pane.doc.canUndo
                    tip: qsTr("Undo")
                    onClicked: pane.doc.undo()
                    visible: pane.width > 560
                }
                IconBtn {
                    objectName: "arm"
                    glyph: "pen"
                    visible: pane.width > 520
                    enabled: pane.ready && pane.doc.canMark
                    chosen: pane.armed !== ""
                    tint: pane.armedStyle ? pane.armedStyle.colour : theme.foreground
                    tip: qsTr("Mark every selection as it is made")
                    onClicked: win.run("armHighlighter")
                    Rectangle {
                        visible: pane.armedStyle !== undefined
                        anchors {
                            bottom: parent.bottom
                            horizontalCenter: parent.horizontalCenter
                            bottomMargin: 2
                        }
                        width: 18
                        height: 3
                        color: pane.armedStyle ? pane.armedStyle.colour : "transparent"
                    }
                }
                IconBtn {
                    glyph: "bookmark"
                    chosen: pane.ready && backend.bookmarks.all.some(mark => mark.page === pane.doc.page)
                    tip: qsTr("Bookmark this page")
                    onClicked: backend.bookmarks.toggle()
                }
                IconBtn {
                    glyph: "spark"
                    visible: backend.settings.aiEnabled
                    tip: qsTr("Ask AI about this paper")
                    onClicked: win.run("askPaper")
                }
                IconBtn {
                    objectName: "split"
                    glyph: "split"
                    chosen: pane.split
                    visible: backend.tabs.all.length > 1 && pane.width > 480
                    tip: pane.split ? qsTr("Back to one pane, keeping every paper open") : qsTr("Read two papers side by side")
                    onClicked: win.run("toggleSplit")
                }
                IconBtn {
                    glyph: "screen"
                    tip: qsTr("Presentation")
                    onClicked: win.run("presentation")
                    visible: pane.width > 560
                }
                IconBtn {
                    glyph: "notes"
                    chosen: pane.notes
                    tip: qsTr("Notes")
                    onClicked: win.run("toggleNotes")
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

            ContentsRail {
                id: contentsPane
                anchors {
                    left: parent.left
                    top: parent.top
                    bottom: parent.bottom
                }
                width: pane.contents ? Math.min(backend.settings.contentsWidth, parent.width * 0.4) : 0
                visible: pane.contents
                doc: pane.doc
                onPageChosen: page => {
                    pane.active.goToPage(page, true);
                    pane.active.focusPages();
                }
                onLeave: pane.active.focusPages()
            }
            Splitter {
                key: "contentsWidth"
                visible: pane.contents
                anchors {
                    left: contentsPane.right
                    leftMargin: -4
                    top: parent.top
                    bottom: parent.bottom
                }
            }

            PageView {
                id: firstView
                objectName: "view0"
                host: pane
                anchors {
                    left: contentsPane.right
                    top: parent.top
                    bottom: parent.bottom
                }
                width: !pane.split ? pane.room : pane.presenting ? (active ? pane.room : 0) : Math.round((pane.room - 1) * backend.settings.splitShare / 100)
                visible: width > 0
                doc: pane.docs[0]
                active: !pane.split || backend.tabs.pane === 0
                framed: pane.split && !pane.presenting
                presenting: pane.presenting && active
                onPicked: pane.pick(doc)
            }
            PageView {
                id: secondView
                objectName: "view1"
                host: pane
                anchors {
                    right: notesPane.left
                    top: parent.top
                    bottom: parent.bottom
                }
                width: !pane.split ? 0 : pane.presenting ? (active ? pane.room : 0) : pane.room - 1 - firstView.width
                visible: width > 0
                doc: pane.split ? pane.docs[1] : null
                active: pane.split && backend.tabs.pane === 1
                framed: pane.split && !pane.presenting
                presenting: pane.presenting && active
                onPicked: pane.pick(doc)
            }
            Rectangle {
                visible: pane.split && !pane.presenting
                anchors {
                    left: firstView.right
                    top: parent.top
                    bottom: parent.bottom
                }
                width: 1
                color: theme.line
            }
            MouseArea {
                objectName: "splitGrip"
                visible: pane.split && !pane.presenting
                anchors {
                    left: firstView.right
                    leftMargin: -3
                    top: parent.top
                    bottom: parent.bottom
                }
                width: 7
                z: 6
                cursorShape: Qt.SplitHCursor
                preventStealing: true
                onDoubleClicked: backend.settings.splitShare = 50
                onPositionChanged: mouse => {
                    const at = mapToItem(pane, mouse.x, 0).x;
                    const from = win.rightToLeft ? pane.width - contentsPane.width - at : at - contentsPane.width;
                    if (pressed)
                        backend.settings.splitShare = Math.round(from * 100 / pane.room);
                }
            }

            Splitter {
                key: "notesWidth"
                fromRight: true
                visible: pane.notes
                anchors {
                    right: notesPane.left
                    rightMargin: -4
                    top: parent.top
                    bottom: parent.bottom
                }
            }
            NotesRail {
                id: notesPane
                anchors {
                    right: parent.right
                    top: parent.top
                    bottom: parent.bottom
                }
                width: pane.notes ? Math.min(backend.settings.notesWidth, parent.width * 0.5) : 0
                visible: pane.notes
                doc: pane.doc
                onLeave: pane.active.focusPages()
            }
        }
    }
}
