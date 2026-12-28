pragma Singleton
import QtQuick

QtObject {
    readonly property int tiny: 10
    readonly property int small: 11
    readonly property int text: 12
    readonly property int body: 13
    readonly property int field: 15
    readonly property int title: 17

    readonly property real faint: 0.5
    readonly property real muted: 0.6
    readonly property real soft: 0.75

    readonly property int corner: Math.min(4, theme.radius)

    readonly property color found: "#ffd000"
    readonly property color foundHere: "#ff8c00"
    readonly property color selection: "#3b82f6"
    readonly property color inkOnMark: "#202020"

    readonly property var pageColours: [
        {
            id: "normal",
            text: qsTr("Normal")
        },
        {
            id: "sepia",
            text: qsTr("Sepia")
        },
        {
            id: "tint",
            text: qsTr("Dark tint")
        },
        {
            id: "night",
            text: qsTr("White on black")
        }
    ]
}
