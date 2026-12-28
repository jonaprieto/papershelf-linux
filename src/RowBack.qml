import QtQuick

Rectangle {
    property bool current: false
    property bool hovered: false

    radius: Look.corner
    color: current ? theme.accent : theme.foreground
    opacity: current ? 0.18 : hovered ? 0.07 : 0
}
