import QtQuick
import QtQuick.Controls

AbstractButton {
    id: pill
    property string name: ""
    property string glyph: ""
    property int tally: -1
    property bool chosen: false
    property bool small: false
    property real widest: 240
    readonly property real around: (small ? 10 : 31) + (tally >= 0 ? 24 : 0) + (glyph !== "" ? 16 : 0)
    readonly property color tint: win.tagColour(name)

    objectName: "tag " + name
    implicitHeight: small ? 17 : 26
    implicitWidth: contentItem.implicitWidth + (small ? 10 : 18)
    focusPolicy: Qt.NoFocus
    text: name
    Accessible.name: name

    background: Rectangle {
        radius: Look.corner
        color: pill.small ? theme.background : pill.chosen ? theme.accent : pill.hovered ? theme.raised : theme.sunken
        border.color: pill.small ? pill.tint : theme.line
        opacity: pill.chosen ? 0.35 : 1
    }
    contentItem: Item {
        implicitWidth: row.implicitWidth
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 5
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                visible: !pill.small
                width: 8
                height: 8
                radius: 4
                color: pill.tint
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(implicitWidth, Math.max(12, pill.widest - pill.around))
                text: pill.name
                elide: Text.ElideRight
                font.pixelSize: pill.small ? Look.tiny : Look.text
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                visible: pill.tally >= 0
                text: pill.tally.toLocaleString(Qt.locale(), 'f', 0)
                font.pixelSize: Look.tiny
                opacity: Look.muted
            }
            Glyph {
                anchors.verticalCenter: parent.verticalCenter
                visible: pill.glyph !== ""
                name: pill.glyph
                width: 11
                height: 11
                opacity: Look.soft
            }
        }
    }
}
