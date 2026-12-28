import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Panel {
    id: panel
    readonly property var citations: backend.citations
    readonly property var settings: backend.settings

    function show() {
        citations.gather();
        open();
        backend.assistant.identifier.refresh();
        list.forceActiveFocus();
        list.currentIndex = 0;
    }

    anchors.centerIn: Overlay.overlay
    width: Math.min(900, parent.width - 32)
    height: Math.min(720, parent.height - 32)

    contentItem: ColumnLayout {
        spacing: 10
        LayoutMirroring.enabled: panel.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: qsTr("Bibliography")
                font.pixelSize: 17
                font.bold: true
                elide: Text.ElideRight
            }
            IconBtn {
                glyph: "gear"
                tip: qsTr("Citation settings")
                onClicked: {
                    panel.close();
                    win.openSettings("citations");
                }
            }
            IconBtn {
                glyph: "close"
                tip: qsTr("Close")
                onClicked: panel.close()
            }
        }
        Label {
            objectName: "bibliographyTally"
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 12
            opacity: 0.65
            text: qsTr("%Ln citations of the papers the library shows now.", "", panel.citations.count) + (panel.citations.incomplete > 0 ? " " + qsTr("%Ln are incomplete.", "", panel.citations.incomplete) : "")
        }
        Flow {
            Layout.fillWidth: true
            spacing: 14
            Choice {
                model: [
                    {
                        id: "biblatex",
                        text: "biblatex"
                    },
                    {
                        id: "classic",
                        text: "BibTeX"
                    }
                ]
                value: panel.settings.bibStandard
                onPicked: id => panel.settings.bibStandard = id
            }
            Choice {
                model: [
                    {
                        id: "alphabetical",
                        text: qsTr("By key")
                    },
                    {
                        id: "folder",
                        text: qsTr("By folder")
                    }
                ]
                value: panel.settings.bibOrder
                onPicked: id => panel.settings.bibOrder = id
            }
            Switch {
                implicitHeight: 30
                focusPolicy: Qt.NoFocus
                text: qsTr("Only complete ones")
                font.pixelSize: 12
                checked: panel.settings.bibCompleteOnly
                onToggled: panel.settings.bibCompleteOnly = checked
            }
        }
        ListView {
            id: list
            objectName: "bibliography"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 2
            reuseItems: true
            keyNavigationEnabled: true
            boundsBehavior: Flickable.StopAtBounds
            highlightMoveDuration: 0
            model: panel.citations
            ScrollBar.vertical: ScrollBar {}
            Keys.onReturnPressed: if (currentIndex >= 0)
                win.editCitation(panel.citations.pathAt(currentIndex))
            delegate: Rectangle {
                id: row
                required property int index
                required property string path
                required property string title
                required property string text
                required property var missing
                required property bool parsed
                required property bool kept
                width: ListView.view.width
                height: column.implicitHeight + 16
                radius: Math.min(4, theme.radius)
                color: ListView.isCurrentItem ? theme.raised : theme.sunken

                ColumnLayout {
                    id: column
                    x: 10
                    y: 8
                    width: parent.width - 20
                    spacing: 4
                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            text: row.title
                            font.pixelSize: 12
                            elide: Text.ElideRight
                            opacity: 0.8
                        }
                        Label {
                            visible: text !== ""
                            text: !row.parsed ? qsTr("Does not read as BibTeX") : row.missing.length > 0 ? qsTr("Missing: %1").arg(row.missing.join(", ")) : row.kept ? qsTr("Kept") : ""
                            font.pixelSize: 11
                            color: row.parsed && row.missing.length === 0 ? theme.foreground : theme.colors.orange || theme.accent
                            opacity: row.parsed && row.missing.length === 0 ? 0.55 : 1
                        }
                        IconBtn {
                            glyph: "pen"
                            size: 14
                            implicitWidth: 26
                            implicitHeight: 26
                            tip: qsTr("Edit this citation")
                            onClicked: win.editCitation(row.path)
                        }
                    }
                    BibText {
                        Layout.fillWidth: true
                        text: row.text
                        LayoutMirroring.enabled: false
                    }
                }
                TapHandler {
                    onTapped: {
                        list.currentIndex = row.index;
                        list.forceActiveFocus();
                    }
                    onDoubleTapped: win.editCitation(row.path)
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            visible: panel.citations.batch
            ProgressBar {
                Layout.fillWidth: true
                from: 0
                to: Math.max(1, panel.citations.total)
                value: panel.citations.done
            }
            Label {
                text: qsTr("%1 of %2").arg(panel.citations.done).arg(panel.citations.total)
                font.pixelSize: 12
                opacity: 0.7
            }
            Btn {
                text: qsTr("Stop")
                onClicked: panel.citations.stop()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Btn {
                objectName: "lookUpAll"
                enabled: !panel.citations.working && panel.citations.incomplete > 0
                text: qsTr("Look up the incomplete")
                tip: qsTr("Asks doi.org, arXiv, Open Library or Crossref, with the DOI or number printed in the paper, else with its title")
                onClicked: win.confirm(qsTr("Look up %Ln incomplete citations? Their DOIs or titles are sent to doi.org, arXiv, Open Library and Crossref, a few seconds each. What is found is kept as it arrives.", "", panel.citations.incomplete), qsTr("Look up"), () => panel.citations.completeAll(false))
            }
            Btn {
                visible: backend.settings.aiEnabled
                enabled: !panel.citations.working && panel.citations.incomplete > 0
                text: qsTr("Ask %1").arg(backend.assistant.identifier.name)
                onClicked: win.confirm(qsTr("Ask %1 to complete %Ln citations? It is one request each, with the text of the first pages. What it answers is kept as it arrives, so read it before you cite.", "", panel.citations.incomplete).arg(backend.assistant.identifier.name), qsTr("Ask"), () => panel.citations.completeAll(true))
            }
            Item {
                Layout.fillWidth: true
            }
            Btn {
                text: qsTr("Copy")
                enabled: panel.citations.count > 0
                onClicked: win.run("copyBibliography")
            }
            Btn {
                primary: true
                text: qsTr("Save as")
                enabled: panel.citations.count > 0
                onClicked: backend.exportBibliography()
            }
        }
    }
}
