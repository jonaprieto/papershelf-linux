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

        PanelTitle {
            text: qsTr("Keyboard shortcuts")
            onClosed: panel.close()
            Btn {
                text: qsTr("Change them")
                onClicked: {
                    panel.close();
                    win.openSettings("keyboard");
                }
            }
        }
        KeyList {
            Layout.fillWidth: true
            Layout.fillHeight: true
            focus: true
        }
    }
}
