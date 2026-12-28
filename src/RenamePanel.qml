import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Panel {
    id: panel
    readonly property var renames: backend.renames
    property int editing: -1
    property bool single: false

    function show(path) {
        single = path !== "";
        editing = -1;
        renames.gather(path);
        open();
        list.forceActiveFocus();
    }
    function edit(row) {
        list.currentIndex = row;
        editing = row;
    }
    function rename() {
        if (renames.chosen > 0 && !renames.working)
            renames.apply();
    }

    anchors.centerIn: Overlay.overlay
    width: Math.min(single ? 640 : 900, parent.width - 32)
    height: single ? implicitHeight : Math.min(720, parent.height - 32)
    onClosed: renames.clear()

    Connections {
        target: panel.renames
        function onPlanned() {
            if (list.currentIndex < 0 && list.count > 0)
                list.currentIndex = 0;
            if (panel.single && panel.visible)
                panel.edit(0);
        }
        function onApplied(whole) {
            if (whole)
                panel.close();
        }
    }

    component Problem: Label {
        font.pixelSize: 11
        color: theme.colors.orange || theme.accent
        elide: Text.ElideRight
    }

    contentItem: ColumnLayout {
        spacing: 10
        LayoutMirroring.enabled: panel.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: panel.single ? qsTr("Rename this paper") : qsTr("Rename the papers listed")
                font.pixelSize: 17
                font.bold: true
                elide: Text.ElideRight
            }
            IconBtn {
                glyph: "gear"
                tip: qsTr("Naming settings")
                onClicked: {
                    panel.close();
                    win.openSettings("names");
                }
            }
            IconBtn {
                glyph: "close"
                tip: qsTr("Close")
                onClicked: panel.close()
            }
        }
        FocusScope {
            id: pattern
            Layout.fillWidth: true
            implicitHeight: patternField.implicitHeight
            visible: !panel.single
            PatternField {
                id: patternField
                anchors {
                    left: parent.left
                    right: parent.right
                }
                onDone: list.forceActiveFocus()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            visible: !panel.single
            Label {
                objectName: "renameTally"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: 12
                opacity: 0.65
                text: panel.renames.count === 0 && !panel.renames.working ? qsTr("All %Ln names already follow the pattern.", "", panel.renames.looked) : qsTr("%Ln names would change", "", panel.renames.count) + " · " + qsTr("%Ln papers looked at", "", panel.renames.looked)
            }
            BusyIndicator {
                running: panel.renames.working
                visible: running
                implicitWidth: 22
                implicitHeight: 22
                padding: 0
            }
            Btn {
                text: qsTr("All")
                enabled: panel.renames.count > 0
                onClicked: panel.renames.chooseAll(true)
            }
            Btn {
                text: qsTr("None")
                enabled: panel.renames.count > 0
                onClicked: panel.renames.chooseAll(false)
            }
        }
        ListView {
            id: list
            objectName: "renames"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: panel.single ? contentHeight : -1
            clip: true
            spacing: 2
            reuseItems: true
            keyNavigationEnabled: true
            boundsBehavior: Flickable.StopAtBounds
            highlightMoveDuration: 0
            readonly property var row: currentItem
            model: panel.renames
            ScrollBar.vertical: ScrollBar {}
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Return && event.modifiers & Qt.ControlModifier)
                    panel.rename();
                else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_E || event.key === Qt.Key_F2) {
                    if (currentIndex >= 0)
                        panel.edit(currentIndex);
                } else if (event.key === Qt.Key_Space && row)
                    panel.renames.choose(currentIndex, !row.chosen);
                else if (event.key === Qt.Key_J)
                    incrementCurrentIndex();
                else if (event.key === Qt.Key_K)
                    decrementCurrentIndex();
                else if (event.key === Qt.Key_Slash)
                    pattern.visible && patternField.focusField();
                else
                    return;
                event.accepted = true;
            }
            delegate: Rectangle {
                id: row
                required property int index
                required property string path
                required property string folder
                required property string was
                required property string name
                required property bool chosen
                required property var missing
                required property bool guessed
                required property string problem
                readonly property bool edited: panel.editing === index
                function keep() {
                    if (edited) {
                        panel.renames.setName(index, field.text);
                        panel.editing = -1;
                    }
                }
                width: ListView.view.width
                height: 50
                radius: Math.min(4, theme.radius)
                color: ListView.isCurrentItem ? theme.raised : theme.sunken
                onEditedChanged: if (edited) {
                    field.text = name;
                    field.forceActiveFocus();
                    field.select(0, name.length - 4);
                } else if (field.activeFocus)
                    list.forceActiveFocus()

                TapHandler {
                    onTapped: {
                        list.currentIndex = row.index;
                        list.forceActiveFocus();
                    }
                    onDoubleTapped: panel.edit(row.index)
                }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 10
                    spacing: 10
                    AbstractButton {
                        objectName: "choose" + row.index
                        visible: !panel.single
                        implicitWidth: 20
                        implicitHeight: 20
                        focusPolicy: Qt.NoFocus
                        Accessible.role: Accessible.CheckBox
                        Accessible.name: row.name
                        Accessible.checked: row.chosen
                        onClicked: panel.renames.choose(row.index, !row.chosen)
                        background: Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: row.chosen ? theme.accent : "transparent"
                            border.color: row.chosen ? theme.accent : theme.line
                        }
                        contentItem: Label {
                            text: row.chosen ? "✓" : ""
                            color: theme.accentForeground
                            font.pixelSize: 13
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        Label {
                            Layout.fillWidth: true
                            visible: !row.edited
                            text: row.name
                            elide: Text.ElideMiddle
                            font.pixelSize: 13
                            opacity: row.chosen ? 1 : 0.5
                            horizontalAlignment: Text.AlignLeft
                        }
                        Field {
                            id: field
                            objectName: row.edited ? "newName" : ""
                            Layout.fillWidth: true
                            visible: row.edited
                            implicitHeight: 26
                            onAccepted: {
                                row.keep();
                                if (panel.single)
                                    panel.rename();
                            }
                            onActiveFocusChanged: if (!activeFocus)
                                row.keep()
                            Keys.onEscapePressed: {
                                panel.editing = -1;
                                if (panel.single)
                                    panel.close();
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label {
                                Layout.fillWidth: true
                                text: row.was
                                elide: Text.ElideMiddle
                                font.pixelSize: 11
                                opacity: 0.55
                                horizontalAlignment: Text.AlignLeft
                            }
                            Problem {
                                visible: text !== ""
                                text: row.problem !== "" ? row.problem : row.missing.length > 0 ? qsTr("Unknown: %1").arg(row.missing.map(part => (patternField.parts[part] || part).toLocaleLowerCase()).join(", ")) : row.guessed ? qsTr("Year from the file's data") : ""
                            }
                        }
                    }
                    Label {
                        visible: panel.width > 760
                        Layout.preferredWidth: 220
                        text: backend.shortPath(row.folder)
                        elide: Text.ElideMiddle
                        font.pixelSize: 11
                        opacity: 0.55
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Btn {
                visible: panel.renames.undoable > 0
                enabled: !panel.renames.working
                text: qsTr("Undo the last renaming")
                tip: qsTr("%Ln papers get their old names back", "", panel.renames.undoable)
                onClicked: win.run("undoRename")
            }
            Item {
                Layout.fillWidth: true
            }
            Btn {
                text: qsTr("Cancel")
                onClicked: panel.close()
            }
            Btn {
                objectName: "applyNames"
                primary: true
                enabled: panel.renames.chosen > 0 && !panel.renames.working
                text: qsTr("Rename %Ln papers", "", panel.renames.chosen)
                onClicked: {
                    list.forceActiveFocus();
                    panel.rename();
                }
            }
        }
    }
}
