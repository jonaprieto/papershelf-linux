import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Panel {
    id: panel
    property var doc: null
    property string level: "document"
    readonly property var all: doc ? doc.scopes() : [""]
    readonly property var folders: all.filter(scope => scope.startsWith("folder:"))
    readonly property string scope: level === "document" ? all[all.length - 1] : level === "folder" ? folders[folders.length - 1] || "" : ""

    anchors.centerIn: Overlay.overlay
    width: Math.min(560, parent.width - 40)

    contentItem: ColumnLayout {
        spacing: 12
        LayoutMirroring.enabled: panel.rightToLeft
        LayoutMirroring.childrenInherit: true

        Label {
            Layout.fillWidth: true
            text: qsTr("What the colours mean here")
            font.pixelSize: 17
            font.bold: true
            wrapMode: Text.Wrap
        }
        Choice {
            model: [
                {
                    id: "document",
                    text: qsTr("This paper")
                },
                {
                    id: "folder",
                    text: qsTr("This folder")
                },
                {
                    id: "library",
                    text: qsTr("Every paper")
                }
            ]
            value: panel.level
            onPicked: id => panel.level = id
        }
        Label {
            Layout.fillWidth: true
            text: panel.level === "library" ? qsTr("The colours for every paper that doesn't say otherwise.") : panel.level === "folder" ? qsTr("Applies to %1 and the folders inside it.").arg(backend.shortPath(panel.scope.substring(7))) : qsTr("Applies to this paper only. Marks already made keep their colour.")
            wrapMode: Text.Wrap
            font.pixelSize: 12
            opacity: 0.65
        }
        StylesEditor {
            Layout.fillWidth: true
            scope: panel.scope
            scopes: panel.level === "library" ? [""] : panel.level === "folder" ? panel.all.filter(scope => !scope.startsWith("document:")) : panel.all
        }
        Btn {
            Layout.alignment: Qt.AlignRight
            primary: true
            text: qsTr("Done")
            onClicked: panel.close()
        }
    }
}
