import QtQuick
import QtQuick.Controls

AbstractButton {
    id: control
    property string glyph: ""
    property string tip: ""
    property bool chosen: false
    property bool tipShown: true
    property color tint: chosen ? theme.accent : theme.foreground
    property real size: 18

    focusPolicy: Qt.NoFocus
    implicitWidth: 32
    implicitHeight: 32
    opacity: enabled ? 1 : 0.35
    Accessible.name: tip

    background: Rectangle {
        radius: Math.min(4, theme.radius)
        color: theme.foreground
        opacity: control.down ? 0.18 : control.hovered ? 0.1 : control.chosen ? 0.07 : 0
    }
    contentItem: Item {
        Glyph {
            anchors.centerIn: parent
            name: control.glyph
            color: control.tint
            width: control.size
            height: control.size
        }
    }

    ToolTip.visible: tipShown && tip !== "" && hovered
    ToolTip.delay: 500
    ToolTip.text: tip
}
