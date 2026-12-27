import QtQuick
import QtQuick.Controls

Rectangle {
    id: bar
    property var doc: null
    property bool onMark: false
    property string currentStyle: ""
    signal noteWanted
    signal askWanted
    signal stylesWanted

    width: row.implicitWidth + 12
    height: 40
    radius: Math.min(8, theme.radius)
    color: theme.background
    border.color: theme.line

    MouseArea { anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.ArrowCursor }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 2

        Repeater {
            model: bar.doc ? bar.doc.styles : []
            delegate: AbstractButton {
                id: swatch
                required property int index
                required property var modelData
                objectName: "swatch" + index
                width: 30
                height: 32
                focusPolicy: Qt.NoFocus
                Accessible.name: modelData.meaning
                onClicked: bar.onMark ? bar.doc.recolour(bar.doc.selectedMark, modelData.id) : bar.doc.highlight(modelData.id)
                contentItem: Item {
                    Rectangle {
                        anchors.centerIn: parent
                        width: swatch.hovered ? 22 : 20
                        height: width
                        radius: width / 2
                        color: swatch.modelData.colour
                        border.width: bar.currentStyle === swatch.modelData.id ? 2 : 0
                        border.color: theme.foreground
                        Label { anchors.centerIn: parent; visible: swatch.index < 9; text: swatch.index + 1; font.pixelSize: 10; color: "#202020"; opacity: 0.7 }
                    }
                }
                ToolTip.visible: hovered
                ToolTip.delay: 250
                ToolTip.text: modelData.meaning !== "" ? modelData.meaning : qsTr("No meaning yet")
            }
        }
        IconBtn { glyph: "plus"; size: 14; tip: qsTr("Change the highlighters"); onClicked: bar.stylesWanted() }
        Rectangle { width: 1; height: 20; color: theme.line; anchors.verticalCenter: parent.verticalCenter }
        IconBtn { glyph: "notes"; tip: qsTr("Write a note"); onClicked: bar.noteWanted() }
        IconBtn { glyph: "copy"; tip: qsTr("Copy the text"); onClicked: win.run("copyText") }
        IconBtn { glyph: "spark"; visible: backend.settings.aiEnabled; tip: qsTr("Ask AI"); onClicked: bar.askWanted() }
        IconBtn { glyph: "trash"; visible: bar.onMark; tip: qsTr("Delete this mark"); onClicked: bar.doc.deleteMark(bar.doc.selectedMark) }
    }
}
