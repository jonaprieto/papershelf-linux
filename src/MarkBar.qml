import QtQuick
import QtQuick.Controls

Rectangle {
    id: bar
    property var doc: null
    property bool onMark: false
    property bool above: false
    property string currentStyle: ""
    property var pointed: null
    readonly property string hintText: pointed ? pointed.hint : ""
    signal noteWanted
    signal askWanted
    signal stylesWanted

    width: row.implicitWidth + 12
    height: 40
    radius: Math.min(8, theme.radius)
    color: theme.background
    border.color: theme.line

    onVisibleChanged: if (!visible)
        pointed = null
    function point(button, on) {
        if (on)
            pointed = button;
        else if (pointed === button)
            pointed = null;
    }

    component BarBtn: IconBtn {
        readonly property string hint: tip
        readonly property color shade: "transparent"
        tipShown: false
        onHoveredChanged: bar.point(this, hovered)
    }

    Rectangle {
        id: hint
        readonly property real middle: bar.pointed ? row.x + bar.pointed.x + bar.pointed.width / 2 : 0
        visible: bar.hintText !== ""
        x: Math.round(Math.max(0, middle - width / 2))
        y: bar.above ? -height - 5 : bar.height + 5
        width: said.implicitWidth + 18 + (dot.visible ? 17 : 0)
        height: 27
        radius: Math.min(6, theme.radius)
        color: theme.foreground
        Rectangle {
            id: dot
            visible: bar.pointed !== null && bar.pointed.shade.a > 0
            x: 9
            anchors.verticalCenter: parent.verticalCenter
            width: 11
            height: 11
            radius: 5.5
            color: bar.pointed ? bar.pointed.shade : "transparent"
        }
        Label {
            id: said
            objectName: "markHint"
            x: dot.visible ? 26 : 9
            anchors.verticalCenter: parent.verticalCenter
            text: bar.hintText
            color: theme.background
            font.pixelSize: Look.text
            font.bold: true
        }
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.ArrowCursor
    }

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
                        border.width: swatch.hovered || bar.currentStyle === swatch.modelData.id ? 2 : 0
                        border.color: theme.foreground
                        Label {
                            anchors.centerIn: parent
                            visible: swatch.index < 9
                            text: swatch.index + 1
                            font.pixelSize: Look.tiny
                            color: Look.inkOnMark
                            opacity: Look.soft
                        }
                    }
                }
                readonly property string hint: modelData.meaning !== "" ? modelData.meaning : qsTr("No meaning yet")
                readonly property color shade: modelData.colour
                onHoveredChanged: bar.point(this, hovered)
            }
        }
        BarBtn {
            glyph: "plus"
            size: 14
            tip: qsTr("Change the highlighters")
            onClicked: bar.stylesWanted()
        }
        Rectangle {
            width: 1
            height: 20
            color: theme.line
            anchors.verticalCenter: parent.verticalCenter
        }
        BarBtn {
            glyph: "notes"
            tip: qsTr("Write a note")
            onClicked: bar.noteWanted()
        }
        BarBtn {
            glyph: "bookmark"
            chosen: bar.doc !== null && backend.bookmarks.all.some(mark => mark.page === bar.doc.page)
            tip: chosen ? qsTr("Remove the bookmark") : qsTr("Bookmark this page")
            onClicked: backend.bookmarks.toggle()
        }
        BarBtn {
            glyph: "copy"
            tip: qsTr("Copy the text")
            onClicked: win.run("copyText")
        }
        BarBtn {
            glyph: "spark"
            visible: backend.settings.aiEnabled
            tip: qsTr("Ask AI")
            onClicked: bar.askWanted()
        }
        BarBtn {
            glyph: "trash"
            visible: bar.onMark
            tip: qsTr("Delete this mark")
            onClicked: bar.doc.deleteMark(bar.doc.selectedMark)
        }
    }
}
