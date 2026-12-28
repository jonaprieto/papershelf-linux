import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

Popup {
    id: panel
    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft

    parent: Overlay.overlay
    modal: true
    focus: true
    padding: 20
    Overlay.modal: Rectangle {
        color: "#80000000"
    }
    Material.roundedScale: theme.radius
    background: Rectangle {
        color: theme.background
        border.color: theme.line
        radius: theme.radius
    }
    enter: Transition {
        NumberAnimation {
            property: "opacity"
            from: 0
            to: 1
            duration: 90
        }
    }
    exit: Transition {
        NumberAnimation {
            property: "opacity"
            to: 0
            duration: 70
        }
    }
}
