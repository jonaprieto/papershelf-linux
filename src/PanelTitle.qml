import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

RowLayout {
    id: head
    property string text: ""
    property string settingsPane: ""
    property string settingsTip: ""
    default property alias extra: middle.data
    signal closed

    Layout.fillWidth: true
    Label {
        Layout.fillWidth: true
        text: head.text
        font.pixelSize: Look.title
        font.bold: true
        elide: Text.ElideRight
    }
    RowLayout {
        id: middle
        visible: children.length > 0
    }
    IconBtn {
        visible: head.settingsPane !== ""
        glyph: "gear"
        tip: head.settingsTip
        onClicked: {
            head.closed();
            win.openSettings(head.settingsPane);
        }
    }
    IconBtn {
        glyph: "close"
        tip: qsTr("Close")
        onClicked: head.closed()
    }
}
