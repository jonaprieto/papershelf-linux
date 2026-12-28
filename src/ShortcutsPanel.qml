import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Panel {
    id: panel
    property bool editable: false

    anchors.centerIn: Overlay.overlay
    width: Math.min(620, parent.width - 40)
    height: Math.min(680, parent.height - 40)

    contentItem: ColumnLayout {
        spacing: 10
        LayoutMirroring.enabled: panel.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: qsTr("Keyboard shortcuts")
                font.pixelSize: 17
                font.bold: true
            }
            Btn {
                text: qsTr("Change them")
                onClicked: {
                    panel.close();
                    win.openSettings("keyboard");
                }
            }
            IconBtn {
                glyph: "close"
                tip: qsTr("Close")
                onClicked: panel.close()
            }
        }
        KeyList {
            Layout.fillWidth: true
            Layout.fillHeight: true
            focus: true
        }
    }
}
