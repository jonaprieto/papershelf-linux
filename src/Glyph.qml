import QtQuick
import QtQuick.Shapes

Item {
    id: glyph
    property string name: ""
    property color color: theme.foreground

    readonly property var paths: ({
            "sidebar": "M3 4 H21 V20 H3 Z M9 4 V20",
            "contents": "M4 6 H4.5 M8 6 H20 M4 12 H4.5 M8 12 H20 M4 18 H4.5 M8 18 H20",
            "notes": "M4 4 H20 V16 H12 L8 20 V16 H4 Z",
            "search": "M10.5 4 A6.5 6.5 0 1 0 10.5 17 A6.5 6.5 0 1 0 10.5 4 M15.5 15.5 L20.5 20.5",
            "close": "M6 6 L18 18 M18 6 L6 18",
            "plus": "M12 5 V19 M5 12 H19",
            "minus": "M5 12 H19",
            "bookmark": "M6 4 H18 V20 L12 15.5 L6 20 Z",
            "trash": "M4 7 H20 M9 7 V4 H15 V7 M6 7 L7 20 H17 L18 7",
            "gear": "M12 8.5 A3.5 3.5 0 1 0 12 15.5 A3.5 3.5 0 1 0 12 8.5 M12 3 V5.5 M12 18.5 V21 M3 12 H5.5 M18.5 12 H21 M5.6 5.6 L7.4 7.4 M16.6 16.6 L18.4 18.4 M18.4 5.6 L16.6 7.4 M7.4 16.6 L5.6 18.4",
            "spark": "M12 3 L13.8 10.2 L21 12 L13.8 13.8 L12 21 L10.2 13.8 L3 12 L10.2 10.2 Z",
            "grid": "M4 4 H10 V10 H4 Z M14 4 H20 V10 H14 Z M4 14 H10 V20 H4 Z M14 14 H20 V20 H14 Z",
            "list": "M4 6 H20 M4 12 H20 M4 18 H20",
            "folder": "M3 6 H10 L12 8.5 H21 V19 H3 Z",
            "chevron": "M9 6 L15 12 L9 18",
            "up": "M6 15 L12 9 L18 15",
            "down": "M6 9 L12 15 L18 9",
            "book": "M4 5 H11 L12 6 L13 5 H20 V19 H13 L12 20 L11 19 H4 Z M12 6 V20",
            "clock": "M12 4 A8 8 0 1 0 12 20 A8 8 0 1 0 12 4 M12 8 V12 L15 14",
            "alert": "M12 4 L21 20 H3 Z M12 10 V14.5 M12 17 V17.5",
            "copy": "M8 8 H20 V20 H8 Z M16 8 V4 H4 V16 H8",
            "colour": "M12 3 C12 3 5.5 10.5 5.5 14.5 A6.5 6.5 0 0 0 18.5 14.5 C18.5 10.5 12 3 12 3 Z",
            "pen": "M5 20 H12 M8 16 L6 14 L15 4 L20 9 L10 17 L8 16 Z",
            "width": "M4 5 V19 M20 5 V19 M7 12 H17 M9.5 9.5 L7 12 L9.5 14.5 M14.5 9.5 L17 12 L14.5 14.5",
            "page": "M6 3 H18 V21 H6 Z",
            "screen": "M3 5 H21 V16 H3 Z M9 20 H15 M12 16 V20",
            "check": "M5 12.5 L10 17.5 L19 7.5",
            "split": "M4 5 H20 V19 H4 Z M12 5 V19",
            "quote": "M4 17 V11 C4 8 6 6.5 9 6 M4 11.5 H9 V17 H4 M14 17 V11 C14 8 16 6.5 19 6 M14 11.5 H19 V17 H14",
            "copies": "M8 4 H19 V16 H8 Z M5 8 V20 H16",
            "rename": "M3 8 H13 M3 16 H13 M17 5 H15 M19 5 H21 M18 5 V19 M17 19 H15 M19 19 H21 M3 8 V16 M21 8 V16",
            "undo": "M8 5 L4 9 L8 13 M4 9 H14 A5 5 0 0 1 14 19 H9"
        })

    implicitWidth: 18
    implicitHeight: 18

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            scale: Qt.size(glyph.width / 24, glyph.height / 24)
            strokeColor: glyph.color
            strokeWidth: 1.6
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg {
                path: glyph.paths[glyph.name] || ""
            }
        }
    }
}
