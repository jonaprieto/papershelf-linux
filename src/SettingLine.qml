import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

RowLayout {
    id: line
    property string text: ""
    property string detail: ""
    default property alias control: holder.data
    Layout.fillWidth: true
    Layout.minimumHeight: 34
    spacing: 16
    ColumnLayout {
        Layout.fillWidth: true
        spacing: 1
        Label {
            Layout.fillWidth: true
            text: line.text
            wrapMode: Text.Wrap
            font.pixelSize: Look.body
        }
        Label {
            Layout.fillWidth: true
            visible: text !== ""
            text: line.detail
            wrapMode: Text.Wrap
            font.pixelSize: Look.small
            opacity: Look.muted
        }
    }
    Row {
        id: holder
        Layout.alignment: Qt.AlignVCenter
        spacing: 6
    }
}
