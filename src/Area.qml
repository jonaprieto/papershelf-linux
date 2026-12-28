import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

TextArea {
    id: area
    property string hint: ""

    topPadding: 8
    bottomPadding: 8
    leftPadding: 10
    rightPadding: 10
    topInset: 0
    bottomInset: 0
    font.pixelSize: Look.body
    wrapMode: TextArea.Wrap
    selectByMouse: true
    Accessible.name: hint
    background: Rectangle {
        color: theme.sunken
        border.color: area.activeFocus ? theme.accent : theme.line
        radius: Math.min(6, theme.radius)
    }

    Label {
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            topMargin: 8
            leftMargin: 10
            rightMargin: 10
        }
        visible: area.text === "" && area.preeditText === ""
        text: area.hint
        font: area.font
        opacity: Look.faint
        wrapMode: Text.Wrap
    }
}
