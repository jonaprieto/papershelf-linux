import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

TextField {
    id: field
    property string hint: ""

    implicitHeight: 34
    topPadding: 0
    bottomPadding: 0
    leftPadding: 10
    rightPadding: 10
    font.pixelSize: Look.body
    verticalAlignment: TextInput.AlignVCenter
    selectByMouse: true
    Accessible.name: hint
    background: Rectangle {
        color: theme.sunken
        border.color: field.activeFocus ? theme.accent : theme.line
        radius: Math.min(6, theme.radius)
    }

    Label {
        anchors.fill: parent
        anchors.leftMargin: field.leftPadding
        anchors.rightMargin: field.rightPadding
        verticalAlignment: Text.AlignVCenter
        visible: field.text === "" && field.preeditText === ""
        text: field.hint
        font: field.font
        opacity: Look.faint
        elide: Text.ElideRight
    }
}
