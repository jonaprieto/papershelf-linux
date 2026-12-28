import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Panel {
    id: panel
    property string path: ""
    readonly property bool asking: backend.assistant.identifier.running

    function edit(where) {
        path = where;
        const paper = backend.shelf.details(where);
        titleField.text = paper.title || (backend.tabs.current && backend.tabs.current.path === where ? backend.tabs.current.title : "");
        authorField.text = paper.author || "";
        yearField.text = paper.year > 0 ? paper.year : "";
        open();
        backend.assistant.identifier.refresh();
        titleField.forceActiveFocus();
        titleField.selectAll();
    }
    function save() {
        backend.saveDetails(path, titleField.text, authorField.text, parseInt(yearField.text) || 0);
        close();
    }

    anchors.centerIn: Overlay.overlay
    width: Math.min(540, parent.width - 40)
    onClosed: backend.assistant.identifier.stop()

    Connections {
        target: backend.assistant
        function onIdentified(path, found) {
            if (path !== panel.path || !panel.opened || found.title === undefined)
                return;
            titleField.text = found.title;
            authorField.text = found.author;
            yearField.text = found.year > 0 ? found.year : "";
        }
    }

    contentItem: ColumnLayout {
        spacing: 10
        LayoutMirroring.enabled: panel.rightToLeft
        LayoutMirroring.childrenInherit: true

        Label {
            Layout.fillWidth: true
            text: qsTr("Details of this paper")
            font.pixelSize: 17
            font.bold: true
        }
        Label {
            Layout.fillWidth: true
            text: backend.shortPath(panel.path)
            font.pixelSize: 11
            opacity: 0.55
            elide: Text.ElideMiddle
        }
        Field {
            id: titleField
            objectName: "titleField"
            Layout.fillWidth: true
            hint: qsTr("Title")
            onAccepted: panel.save()
        }
        RowLayout {
            Layout.fillWidth: true
            Field {
                id: authorField
                Layout.fillWidth: true
                hint: qsTr("Authors")
                onAccepted: panel.save()
            }
            Field {
                id: yearField
                Layout.preferredWidth: 80
                hint: qsTr("Year")
                validator: IntValidator {
                    bottom: 0
                    top: 2200
                }
                onAccepted: panel.save()
            }
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 12
            opacity: 0.65
            text: qsTr("Kept in the library only. The PDF doesn't change.")
        }
        RowLayout {
            Layout.fillWidth: true
            Btn {
                visible: backend.settings.aiEnabled && !panel.asking
                text: qsTr("Ask %1").arg(backend.assistant.identifier.name)
                tip: qsTr("Sends the text of the first pages and suggests the details")
                onClicked: backend.assistant.identify(panel.path)
            }
            BusyIndicator {
                visible: panel.asking
                running: visible
                implicitWidth: 26
                implicitHeight: 26
                padding: 0
            }
            Item {
                Layout.fillWidth: true
            }
            Btn {
                text: qsTr("Cancel")
                onClicked: panel.close()
            }
            Btn {
                primary: true
                text: qsTr("Save")
                onClicked: panel.save()
            }
        }
    }
}
