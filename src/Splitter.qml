import QtQuick

MouseArea {
    id: grip
    property string key: ""
    property bool fromRight: false
    property real started: 0
    property real from: 0

    width: 7
    z: 5
    cursorShape: Qt.SplitHCursor
    preventStealing: true
    onPressed: mouse => {
        from = mapToItem(null, mouse.x, 0).x;
        started = backend.settings[key];
    }
    onPositionChanged: mouse => {
        if (!pressed)
            return;
        const moved = mapToItem(null, mouse.x, 0).x - from;
        const away = fromRight !== (Qt.application.layoutDirection === Qt.RightToLeft);
        backend.settings[key] = Math.round(started + (away ? -moved : moved));
    }
}
