import QtQuick
import QtQuick.Layouts

Item {
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        anchors.topMargin: 0
        KeyList {
            Layout.fillWidth: true
            Layout.fillHeight: true
            editable: true
        }
        Btn {
            text: qsTr("Standard shortcuts")
            onClicked: backend.commands.restoreAll()
        }
    }
}
