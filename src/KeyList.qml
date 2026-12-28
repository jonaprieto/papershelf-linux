import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: keys
    property bool editable: false
    property string recording: ""
    property string wanted: ""
    property string words: ""
    readonly property var rows: backend.commands.list.filter(command => (editable || command.keys !== "") && (words === "" || (command.title + " " + command.keys + " " + command.aliases).toLowerCase().includes(words.toLowerCase())))

    spacing: 8

    function record(id) {
        recording = id;
        wanted = "";
        catcher.forceActiveFocus();
    }
    function finish() {
        recording = "";
        wanted = "";
    }

    Field {
        Layout.fillWidth: true
        hint: qsTr("Search the shortcuts")
        onTextEdited: keys.words = text
    }

    Item {
        id: catcher
        objectName: "keyCatcher"
        Keys.onShortcutOverride: event => event.accepted = keys.recording !== ""
        Keys.onPressed: event => {
            if (keys.recording === "")
                return;
            event.accepted = true;
            if (event.key === Qt.Key_Escape) {
                keys.finish();
                return;
            }
            const sequence = backend.commands.sequenceFor(event.key, event.modifiers);
            if (sequence === "")
                return;
            if (backend.commands.holderOf(sequence, keys.recording) === "") {
                backend.commands.rebind(keys.recording, sequence);
                keys.finish();
            } else
                keys.wanted = sequence;
        }
        onActiveFocusChanged: if (!activeFocus && keys.wanted === "")
            keys.finish()
    }

    ListView {
        id: list
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: keys.rows
        ScrollBar.vertical: ScrollBar {}
        delegate: ColumnLayout {
            id: row
            required property int index
            required property var modelData
            readonly property bool heads: index === 0 || keys.rows[index - 1] && keys.rows[index - 1].group !== modelData.group
            readonly property bool recordingHere: keys.recording === modelData.id
            width: ListView.view.width - 12
            spacing: 2

            Label {
                visible: row.heads
                Layout.topMargin: 10
                text: row.modelData.group
                font.pixelSize: Look.small
                font.bold: true
                opacity: Look.muted
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                Label {
                    Layout.fillWidth: true
                    text: row.modelData.title
                    elide: Text.ElideRight
                    font.pixelSize: Look.body
                }
                IconBtn {
                    visible: keys.editable && row.modelData.changed
                    glyph: "undo"
                    size: 13
                    implicitWidth: 26
                    implicitHeight: 26
                    tip: qsTr("Use the standard key")
                    onClicked: backend.commands.restore(row.modelData.id)
                }
                IconBtn {
                    visible: keys.editable && row.modelData.keys !== "" && !row.recordingHere
                    glyph: "close"
                    size: 11
                    implicitWidth: 24
                    implicitHeight: 24
                    tip: qsTr("Remove the key")
                    onClicked: backend.commands.rebind(row.modelData.id, "")
                }
                AbstractButton {
                    id: cap
                    objectName: "key-" + row.modelData.id
                    visible: keys.editable || row.modelData.keys !== ""
                    focusPolicy: Qt.NoFocus
                    implicitWidth: Math.max(74, capLabel.implicitWidth + 18)
                    implicitHeight: 24
                    hoverEnabled: keys.editable
                    onClicked: if (keys.editable)
                        keys.record(row.modelData.id)
                    background: Rectangle {
                        color: theme.sunken
                        border.color: row.recordingHere ? theme.accent : theme.line
                        radius: Look.corner
                    }
                    contentItem: Label {
                        id: capLabel
                        text: row.recordingHere ? (keys.wanted !== "" ? keys.wanted : qsTr("Press a key")) : row.modelData.keys !== "" ? row.modelData.keys : qsTr("None")
                        opacity: row.modelData.keys !== "" || row.recordingHere ? 1 : 0.4
                        font.pixelSize: Look.small
                        font.family: "monospace"
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }
            RowLayout {
                visible: row.recordingHere && keys.wanted !== ""
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    font.pixelSize: Look.text
                    color: theme.colors.orange || theme.accent
                    text: visible ? qsTr("%1 already does: %2").arg(keys.wanted).arg(backend.commands.titleOf(backend.commands.holderOf(keys.wanted, row.modelData.id))) : ""
                }
                Btn {
                    text: qsTr("Cancel")
                    onClicked: keys.finish()
                }
                Btn {
                    primary: true
                    text: qsTr("Take it anyway")
                    onClicked: {
                        backend.commands.rebind(row.modelData.id, keys.wanted);
                        keys.finish();
                    }
                }
            }
        }
    }
}
