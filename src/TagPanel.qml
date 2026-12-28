import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Panel {
    id: panel
    property string path: ""
    property var offered: []
    readonly property var paper: backend.shelf.tags && path !== "" ? backend.shelf.details(path) : ({})
    readonly property var has: paper.tags || []
    readonly property bool asking: backend.assistant.identifier.running
    readonly property var rows: {
        const text = field.text.trim().toLowerCase();
        const out = backend.shelf.tags.filter(tag => !has.includes(tag.name) && tag.name.toLowerCase().includes(text)).map(tag => ({
                    name: tag.name,
                    tally: tag.count,
                    fresh: false
                }));
        if (text !== "" && !backend.shelf.tags.some(tag => tag.name.toLowerCase() === text))
            out.push({
                name: field.text.trim(),
                tally: -1,
                fresh: true
            });
        return out;
    }

    function edit(where) {
        path = where;
        offered = [];
        field.text = "";
        open();
        backend.assistant.identifier.refresh();
        field.forceActiveFocus();
    }
    function add(names) {
        backend.changeTags(path, names, []);
        offered = offered.filter(name => !names.includes(name));
        field.text = "";
        list.currentIndex = 0;
        field.forceActiveFocus();
    }

    anchors.centerIn: Overlay.overlay
    width: Math.min(460, parent.width - 40)
    onClosed: backend.assistant.identifier.stop()

    Connections {
        target: backend.assistant
        function onTagsSuggested(path, tags) {
            if (path === panel.path && panel.opened)
                panel.offered = tags;
        }
    }

    contentItem: ColumnLayout {
        spacing: 10
        LayoutMirroring.enabled: panel.rightToLeft
        LayoutMirroring.childrenInherit: true

        Label {
            Layout.fillWidth: true
            text: qsTr("Tags of this paper")
            font.pixelSize: 17
            font.bold: true
        }
        Label {
            Layout.fillWidth: true
            text: panel.paper.title || backend.shortPath(panel.path)
            font.pixelSize: 12
            opacity: 0.6
            elide: Text.ElideRight
        }
        Flow {
            Layout.fillWidth: true
            visible: panel.has.length > 0
            spacing: 6
            Repeater {
                model: panel.has
                delegate: TagPill {
                    required property string modelData
                    name: modelData
                    glyph: "close"
                    onClicked: backend.changeTags(panel.path, [], [modelData])
                    ToolTip.visible: hovered
                    ToolTip.delay: 500
                    ToolTip.text: qsTr("Remove this tag")
                }
            }
        }
        Field {
            id: field
            objectName: "tagField"
            Layout.fillWidth: true
            hint: qsTr("Find or write a tag")
            onTextEdited: list.currentIndex = 0
            Keys.onDownPressed: list.incrementCurrentIndex()
            Keys.onUpPressed: list.decrementCurrentIndex()
            onAccepted: if (panel.rows[list.currentIndex])
                panel.add([panel.rows[list.currentIndex].name])
            else
                panel.close()
        }
        ListView {
            id: list
            objectName: "tagList"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, 220)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            highlightMoveDuration: 0
            model: panel.rows
            onCountChanged: currentIndex = Math.min(Math.max(0, currentIndex), count - 1)
            ScrollBar.vertical: ScrollBar {}
            delegate: AbstractButton {
                id: row
                required property int index
                required property var modelData
                width: ListView.view.width
                height: 30
                focusPolicy: Qt.NoFocus
                Accessible.name: modelData.name
                onClicked: panel.add([modelData.name])
                background: Rectangle {
                    radius: Math.min(4, theme.radius)
                    color: row.ListView.isCurrentItem ? theme.accent : theme.foreground
                    opacity: row.ListView.isCurrentItem ? 0.18 : row.hovered ? 0.06 : 0
                }
                contentItem: RowLayout {
                    spacing: 8
                    Rectangle {
                        Layout.leftMargin: 8
                        Layout.preferredWidth: 8
                        Layout.preferredHeight: 8
                        radius: 4
                        color: win.tagColour(row.modelData.name)
                    }
                    Label {
                        Layout.fillWidth: true
                        text: row.modelData.fresh ? qsTr("New tag “%1”").arg(row.modelData.name) : row.modelData.name
                        elide: Text.ElideRight
                        font.pixelSize: 13
                    }
                    Label {
                        Layout.rightMargin: 8
                        visible: row.modelData.tally > 0
                        text: row.modelData.tally.toLocaleString(Qt.locale(), 'f', 0)
                        font.pixelSize: 11
                        opacity: 0.55
                    }
                }
            }
        }
        Flow {
            Layout.fillWidth: true
            visible: panel.offered.length > 0
            spacing: 6
            Label {
                height: 26
                verticalAlignment: Text.AlignVCenter
                text: qsTr("Suggested:")
                font.pixelSize: 12
                opacity: 0.6
            }
            Repeater {
                model: panel.offered
                delegate: TagPill {
                    required property string modelData
                    name: modelData
                    glyph: "plus"
                    onClicked: panel.add([modelData])
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Btn {
                objectName: "suggestTags"
                visible: backend.settings.aiEnabled && !panel.asking
                text: qsTr("Ask %1").arg(backend.assistant.identifier.name)
                tip: qsTr("Sends the text of the first pages and the names of your tags, and suggests some")
                onClicked: backend.assistant.suggestTags(panel.path)
            }
            BusyIndicator {
                visible: panel.asking
                running: visible
                implicitWidth: 26
                implicitHeight: 26
                padding: 0
            }
            Btn {
                visible: panel.offered.length > 1
                text: qsTr("Add them all")
                onClicked: panel.add(panel.offered)
            }
            Item {
                Layout.fillWidth: true
            }
            Btn {
                primary: true
                text: qsTr("Done")
                onClicked: panel.close()
            }
        }
    }
}
