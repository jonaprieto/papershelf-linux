import QtQuick

Rectangle {
    property rect area
    property real ratio: 1
    property real around: 0

    x: area.x * ratio - around
    y: area.y * ratio - around
    width: area.width * ratio + 2 * around
    height: area.height * ratio + 2 * around
}
