import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Panel {
    id: panel
    readonly property var duplicates: backend.duplicates
    readonly property var files: list.currentItem ? list.currentItem["files"] : []
    readonly property string keeper: list.currentItem ? list.currentItem["keeper"] : ""
    readonly property var kept: files.find(file => file.path === keeper) || ({})
    readonly property var kinds: ({
            "bytes": qsTr("Identical files"),
            "text": qsTr("Same opening pages"),
            "name": qsTr("Similar names")
        })

    function show() {
        duplicates.look();
        open();
        list.forceActiveFocus();
    }
    function keepNext(by) {
        const at = files.findIndex(file => file.path === keeper);
        if (at + by >= 0 && at + by < files.length)
            duplicates.keep(list.currentIndex, files[at + by].path);
    }
    function trashIdentical() {
        win.confirm(qsTr("Move %Ln identical copies to the trash? One file of each group stays.", "", duplicates.identical), qsTr("Move to the trash"), () => duplicates.trashIdentical());
    }

    anchors.centerIn: Overlay.overlay
    width: Math.min(1080, parent.width - 32)
    height: Math.min(720, parent.height - 32)
    onClosed: if (duplicates.working)
        duplicates.stop()

    component Fact: RowLayout {
        id: fact
        property string name: ""
        property string value: ""
        property bool differs: false
        Layout.fillWidth: true
        visible: value !== ""
        spacing: 8
        Label {
            Layout.preferredWidth: 62
            Layout.alignment: Qt.AlignTop
            text: fact.name
            font.pixelSize: 11
            opacity: 0.55
            elide: Text.ElideRight
        }
        Label {
            Layout.fillWidth: true
            text: fact.value
            font.pixelSize: 12
            font.bold: fact.differs
            wrapMode: Text.WrapAnywhere
            maximumLineCount: 3
            elide: Text.ElideRight
            color: fact.differs ? theme.accent : theme.foreground
        }
    }

    contentItem: ColumnLayout {
        spacing: 10
        LayoutMirroring.enabled: panel.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: qsTr("Duplicates")
                font.pixelSize: 17
                font.bold: true
                elide: Text.ElideRight
            }
            Btn {
                text: panel.duplicates.working ? qsTr("Stop") : qsTr("Look again")
                onClicked: panel.duplicates.working ? panel.duplicates.stop() : panel.duplicates.look()
            }
            IconBtn {
                glyph: "close"
                tip: qsTr("Close")
                onClicked: panel.close()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Label {
                objectName: "duplicatesTally"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: 12
                opacity: 0.65
                text: panel.duplicates.working ? (panel.duplicates.total > 0 ? qsTr("Comparing files: %1 of %2").arg(panel.duplicates.done).arg(panel.duplicates.total) : qsTr("Comparing the papers")) : panel.duplicates.count === 0 ? qsTr("No duplicates found.") : qsTr("%Ln papers have copies", "", panel.duplicates.count) + " · " + qsTr("%1 could be freed").arg(win.size(panel.duplicates.reclaimable))
            }
            BusyIndicator {
                running: panel.duplicates.working
                visible: running
                implicitWidth: 22
                implicitHeight: 22
                padding: 0
            }
            Btn {
                visible: panel.duplicates.dismissed > 0
                text: qsTr("Ask again about %Ln kept", "", panel.duplicates.dismissed)
                tip: qsTr("Shows the groups you said were not duplicates")
                onClicked: panel.duplicates.askAgain()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12

            ListView {
                id: list
                objectName: "duplicates"
                Layout.preferredWidth: Math.min(300, panel.width * 0.32)
                Layout.fillHeight: true
                clip: true
                spacing: 2
                reuseItems: true
                keyNavigationEnabled: true
                boundsBehavior: Flickable.StopAtBounds
                highlightMoveDuration: 0
                model: panel.duplicates
                onCountChanged: if (count > 0 && currentIndex < 0)
                    currentIndex = 0
                ScrollBar.vertical: ScrollBar {}
                section.property: "kind"
                section.delegate: Label {
                    required property string section
                    width: ListView.view.width
                    topPadding: 8
                    bottomPadding: 4
                    leftPadding: 8
                    text: panel.kinds[section] || ""
                    font.pixelSize: 11
                    font.bold: true
                    opacity: 0.55
                }
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_J)
                        incrementCurrentIndex();
                    else if (event.key === Qt.Key_K)
                        decrementCurrentIndex();
                    else if (event.key === Qt.Key_Right || event.key === Qt.Key_L)
                        panel.keepNext(panel.rightToLeft ? -1 : 1);
                    else if (event.key === Qt.Key_Left || event.key === Qt.Key_H)
                        panel.keepNext(panel.rightToLeft ? 1 : -1);
                    else if (event.key === Qt.Key_Delete)
                        panel.duplicates.trashOthers(currentIndex);
                    else if (event.key === Qt.Key_N)
                        panel.duplicates.dismiss(currentIndex);
                    else
                        return;
                    event.accepted = true;
                }
                delegate: Rectangle {
                    id: group
                    required property int index
                    required property string title
                    required property var files
                    required property string keeper
                    width: ListView.view.width
                    height: 44
                    radius: Math.min(4, theme.radius)
                    color: ListView.isCurrentItem ? theme.raised : theme.sunken
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        spacing: 0
                        Label {
                            Layout.fillWidth: true
                            Layout.topMargin: 5
                            text: group.title
                            elide: Text.ElideRight
                            font.pixelSize: 12
                        }
                        Label {
                            Layout.fillWidth: true
                            Layout.bottomMargin: 5
                            text: qsTr("%Ln copies", "", group.files.length)
                            font.pixelSize: 11
                            opacity: 0.55
                        }
                    }
                    TapHandler {
                        onTapped: {
                            list.currentIndex = group.index;
                            list.forceActiveFocus();
                        }
                    }
                }
            }

            ListView {
                id: cards
                Layout.fillWidth: true
                Layout.fillHeight: true
                orientation: ListView.Horizontal
                clip: true
                spacing: 10
                boundsBehavior: Flickable.StopAtBounds
                model: panel.files
                ScrollBar.horizontal: ScrollBar {}
                delegate: Rectangle {
                    id: card
                    required property int index
                    required property var modelData
                    readonly property bool stays: modelData.path === panel.keeper
                    width: Math.max(230, Math.min(340, (cards.width - cards.spacing * (cards.count - 1)) / Math.max(1, cards.count)))
                    height: cards.height - 12
                    radius: Math.min(6, theme.radius)
                    color: theme.sunken
                    border.color: stays ? theme.accent : theme.line
                    border.width: stays ? 2 : 1

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 6
                        Image {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.minimumHeight: 60
                            asynchronous: true
                            fillMode: Image.PreserveAspectFit
                            source: card.modelData.locked || card.modelData.broken ? "" : "image://cover/" + card.modelData.stamp + "/" + encodeURIComponent(card.modelData.path)
                        }
                        Label {
                            Layout.fillWidth: true
                            text: card.modelData.name
                            font.pixelSize: 13
                            font.bold: true
                            wrapMode: Text.WrapAnywhere
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                        Fact {
                            name: qsTr("Folder")
                            value: backend.shortPath(card.modelData.folder)
                            differs: card.modelData.folder !== panel.kept.folder
                        }
                        Fact {
                            name: qsTr("Size")
                            value: win.size(card.modelData.size)
                            differs: card.modelData.size !== panel.kept.size
                        }
                        Fact {
                            name: qsTr("Pages")
                            value: card.modelData.pages
                            differs: card.modelData.pages !== panel.kept.pages
                        }
                        Fact {
                            name: qsTr("Marks")
                            value: card.modelData.marks >= 0 ? card.modelData.marks : ""
                            differs: card.modelData.marks !== panel.kept.marks
                        }
                        Fact {
                            name: qsTr("Changed")
                            value: card.modelData.changed
                            differs: card.modelData.stamp !== panel.kept.stamp
                        }
                        Fact {
                            name: qsTr("Tags")
                            value: card.modelData.tags.join(", ")
                            differs: value !== (panel.kept.tags || []).join(", ")
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 4
                            Btn {
                                objectName: "keep" + card.index
                                primary: card.stays
                                text: card.stays ? qsTr("This one stays") : qsTr("Keep this one")
                                onClicked: panel.duplicates.keep(list.currentIndex, card.modelData.path)
                            }
                            Btn {
                                text: qsTr("Open")
                                onClicked: {
                                    panel.close();
                                    backend.open(card.modelData.path);
                                }
                            }
                            IconBtn {
                                visible: !card.stays && cards.count > 2
                                glyph: "trash"
                                size: 16
                                tip: qsTr("Move only this copy to the trash")
                                onClicked: panel.duplicates.trash(list.currentIndex, card.modelData.path)
                            }
                        }
                    }
                }
            }
        }
        Label {
            Layout.fillWidth: true
            visible: panel.duplicates.count > 0
            wrapMode: Text.Wrap
            font.pixelSize: 11
            opacity: 0.6
            text: qsTr("The copy that stays takes the tags, bookmarks and citation of the others. Marks made in another copy go to the trash with it.")
        }
        RowLayout {
            Layout.fillWidth: true
            Btn {
                objectName: "trashIdentical"
                visible: panel.duplicates.identical > 0
                enabled: !panel.duplicates.working
                text: qsTr("Trash %Ln identical copies", "", panel.duplicates.identical)
                onClicked: panel.trashIdentical()
            }
            Item {
                Layout.fillWidth: true
            }
            Btn {
                objectName: "notDuplicates"
                enabled: panel.files.length > 0
                text: qsTr("Keep them all")
                tip: qsTr("Does not ask about this group again")
                onClicked: panel.duplicates.dismiss(list.currentIndex)
            }
            Btn {
                objectName: "trashOthers"
                primary: true
                enabled: panel.files.length > 1 && !panel.duplicates.working
                text: qsTr("Trash the other %Ln", "", Math.max(0, panel.files.length - 1))
                onClicked: panel.duplicates.trashOthers(list.currentIndex)
            }
        }
    }
}
