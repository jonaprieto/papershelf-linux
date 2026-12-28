import QtQuick
import QtQuick.Controls

Row {
    id: choice
    property var model: []
    property string value: ""
    signal picked(string id)

    Repeater {
        model: choice.model
        delegate: AbstractButton {
            id: option
            required property int index
            required property var modelData
            readonly property bool on: choice.value === modelData.id
            objectName: "choice-" + modelData.id
            width: label.implicitWidth + 22
            height: 30
            focusPolicy: Qt.NoFocus
            Accessible.name: modelData.text
            onClicked: choice.picked(modelData.id)
            background: Rectangle {
                color: option.on ? theme.accent : option.hovered ? theme.raised : theme.sunken
                border.color: option.on ? theme.accent : theme.line
                radius: Math.min(4, theme.radius)
            }
            contentItem: Label {
                id: label
                text: option.modelData.text
                font.pixelSize: 12
                color: option.on ? theme.accentForeground : theme.foreground
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
    }
}
