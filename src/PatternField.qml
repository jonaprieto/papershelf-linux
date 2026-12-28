import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ColumnLayout {
    id: pattern
    readonly property var renames: backend.renames
    readonly property var parts: ({
            "title": qsTr("Title"),
            "author:surname": qsTr("Surname"),
            "author": qsTr("Authors"),
            "year": qsTr("Year"),
            "date": qsTr("Date"),
            "journal": qsTr("Journal"),
            "publisher": qsTr("Publisher"),
            "name": qsTr("File name"),
            "folder": qsTr("Folder"),
            "counter": qsTr("Number")
        })
    readonly property var examples: ["[date]-[name]", "[author:surname]-[year]-[title:max60]", "[year]-[author:surname]-[title:max60]", "[author:surname]-[title]", "[title]"]
    signal done

    function focusField() {
        field.forceActiveFocus();
        field.selectAll();
    }

    spacing: 6

    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        Field {
            id: field
            objectName: "namePattern"
            Layout.fillWidth: true
            hint: qsTr("Pattern for the names")
            font.family: "monospace"
            LayoutMirroring.enabled: false
            text: backend.settings.namePattern
            onTextEdited: backend.settings.namePattern = text
            onAccepted: pattern.done()
        }
        Btn {
            text: qsTr("Patterns")
            onClicked: menu.popup(this, 0, height)
            Menu {
                id: menu
                width: 340
                Repeater {
                    model: pattern.examples
                    delegate: MenuItem {
                        required property string modelData
                        text: modelData
                        checkable: true
                        checked: backend.settings.namePattern === modelData
                        onTriggered: backend.settings.namePattern = modelData
                    }
                }
            }
        }
    }
    Flow {
        Layout.fillWidth: true
        spacing: 4
        Repeater {
            model: Object.keys(pattern.parts)
            delegate: AbstractButton {
                id: chip
                required property string modelData
                objectName: "part-" + modelData
                focusPolicy: Qt.NoFocus
                implicitHeight: 24
                implicitWidth: label.implicitWidth + 16
                Accessible.name: pattern.parts[modelData]
                onClicked: {
                    field.insert(field.cursorPosition, "[" + modelData + "]");
                    backend.settings.namePattern = field.text;
                    field.forceActiveFocus();
                }
                background: Rectangle {
                    radius: Look.corner
                    color: chip.hovered ? theme.raised : theme.sunken
                    border.color: theme.line
                }
                contentItem: Label {
                    id: label
                    text: pattern.parts[chip.modelData]
                    font.pixelSize: Look.small
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                ToolTip.visible: hovered
                ToolTip.delay: 500
                ToolTip.text: "[" + modelData + "]"
            }
        }
    }
    Label {
        Layout.fillWidth: true
        visible: pattern.renames.unknown.length > 0
        wrapMode: Text.Wrap
        font.pixelSize: Look.small
        color: theme.colors.orange || theme.accent
        text: qsTr("%1 is not a field, so it stays as it is written.").arg(pattern.renames.unknown.join(" "))
    }
}
