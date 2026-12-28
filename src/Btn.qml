import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

Button {
    id: control
    property bool primary: false
    property bool chosen: false
    property string tip: ""

    flat: !primary
    focusPolicy: Qt.NoFocus
    leftPadding: 12
    rightPadding: 12
    topInset: 2
    bottomInset: 2
    background: Rectangle {
        radius: Math.min(6, theme.radius)
        color: control.primary ? theme.accent : control.hovered ? theme.raised : "transparent"
        border.color: control.primary || control.flat && !control.hovered ? "transparent" : theme.line
        opacity: control.enabled ? control.down ? 0.8 : 1 : 0.45
    }
    implicitHeight: 34
    font.pixelSize: Look.body
    font.capitalization: Font.MixedCase
    Accessible.name: text !== "" ? text : tip

    contentItem: Label {
        text: control.text
        font: control.font
        opacity: control.enabled ? 1 : 0.45
        color: control.primary ? theme.accentForeground : control.chosen ? theme.accent : theme.foreground
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    ToolTip.visible: tip !== "" && hovered
    ToolTip.delay: 500
    ToolTip.text: tip
}
