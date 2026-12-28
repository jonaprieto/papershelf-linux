import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ListView {
    id: strip
    property int pane: 0
    readonly property int first: pane === 1 ? backend.split : 0

    orientation: ListView.Horizontal
    layoutDirection: win.rightToLeft ? Qt.RightToLeft : Qt.LeftToRight
    spacing: 2
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    model: pane === 1 ? backend.tabs.slice(backend.split) : backend.split > 0 ? backend.tabs.slice(0, backend.split) : backend.tabs
    currentIndex: backend.currentIndex >= first && backend.currentIndex < first + count ? backend.currentIndex - first : -1
    highlightMoveDuration: 0

    delegate: AbstractButton {
        id: tab
        required property int index
        required property var modelData
        readonly property int place: strip.first + index
        readonly property bool current: place === backend.currentIndex
        readonly property bool shown: current || (win.reading && backend.split > 0 && backend.panes[strip.pane] === modelData)
        objectName: "tab" + place
        width: Math.max(90, Math.min(210, (strip.width - strip.count * 2) / Math.max(1, strip.count)))
        height: ListView.view ? ListView.view.height : 40
        topInset: 5
        bottomInset: 5
        focusPolicy: Qt.NoFocus
        Accessible.name: modelData ? modelData.title : ""
        onClicked: backend.currentIndex = place
        background: Rectangle {
            radius: Math.min(6, theme.radius)
            color: tab.shown ? theme.raised : tab.hovered ? theme.sunken : "transparent"
            border.color: tab.current ? theme.line : "transparent"
        }
        contentItem: RowLayout {
            spacing: 2
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                text: tab.modelData ? tab.modelData.title : ""
                elide: Text.ElideRight
                font.pixelSize: 12
                opacity: tab.current ? 1 : 0.7
            }
            IconBtn {
                glyph: "close"
                size: 11
                implicitWidth: 22
                implicitHeight: 22
                visible: tab.hovered || tab.current
                tip: qsTr("Close")
                onClicked: backend.closeTab(tab.place)
            }
        }
        TapHandler {
            acceptedButtons: Qt.MiddleButton
            onTapped: backend.closeTab(tab.place)
        }
        TapHandler {
            acceptedButtons: Qt.RightButton
            onTapped: {
                choices.place = tab.place;
                choices.popup();
            }
        }
        ToolTip.visible: hovered
        ToolTip.delay: 700
        ToolTip.text: modelData ? modelData.title + "\n" + backend.shortPath(modelData.path) : ""
    }

    Menu {
        id: choices
        property int place: 0
        MenuItem {
            text: backend.split > 0 ? qsTr("Move to the other pane") : qsTr("Read side by side")
            enabled: backend.tabs.length > 1
            onTriggered: backend.putBeside(choices.place)
        }
        MenuItem {
            text: qsTr("Back to one pane")
            enabled: backend.split > 0
            onTriggered: backend.joinPanes()
        }
        MenuItem {
            text: qsTr("Close")
            onTriggered: backend.closeTab(choices.place)
        }
        MenuItem {
            text: qsTr("Close every tab")
            onTriggered: backend.closeAllTabs()
        }
    }
}
