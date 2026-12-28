import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Panel {
    id: panel
    property string pane: "reading"
    readonly property var settings: backend.settings
    readonly property var panes: [
        {
            id: "reading",
            text: qsTr("Reading"),
            glyph: "book"
        },
        {
            id: "library",
            text: qsTr("Library"),
            glyph: "folder"
        },
        {
            id: "highlighters",
            text: qsTr("Highlighters"),
            glyph: "pen"
        },
        {
            id: "notes",
            text: qsTr("Marks and notes"),
            glyph: "notes"
        },
        {
            id: "names",
            text: qsTr("File names"),
            glyph: "rename"
        },
        {
            id: "citations",
            text: qsTr("Citations"),
            glyph: "quote"
        },
        {
            id: "ai",
            text: qsTr("AI"),
            glyph: "spark"
        },
        {
            id: "passwords",
            text: qsTr("Passwords"),
            glyph: "alert"
        },
        {
            id: "keyboard",
            text: qsTr("Keyboard"),
            glyph: "list"
        }
    ]

    anchors.centerIn: Overlay.overlay
    width: Math.min(860, parent.width - 32)
    height: Math.min(640, parent.height - 32)
    padding: 0
    onOpened: backend.assistant.agent.refresh()

    contentItem: Item {
        LayoutMirroring.enabled: panel.rightToLeft
        LayoutMirroring.childrenInherit: true
        RowLayout {
            anchors.fill: parent
            spacing: 0

            Rectangle {
                Layout.fillHeight: true
                Layout.preferredWidth: 180
                color: theme.sunken
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 2
                    Label {
                        Layout.margins: 8
                        text: qsTr("Settings")
                        font.pixelSize: Look.title
                        font.bold: true
                    }
                    Repeater {
                        model: panel.panes
                        delegate: AbstractButton {
                            id: tab
                            required property var modelData
                            objectName: "pane-" + modelData.id
                            Layout.fillWidth: true
                            implicitHeight: 32
                            focusPolicy: Qt.NoFocus
                            Accessible.name: modelData.text
                            onClicked: panel.pane = modelData.id
                            background: RowBack {
                                current: panel.pane === tab.modelData.id
                                hovered: tab.hovered
                            }
                            contentItem: RowLayout {
                                spacing: 8
                                Glyph {
                                    Layout.leftMargin: 8
                                    Layout.preferredWidth: 15
                                    Layout.preferredHeight: 15
                                    name: tab.modelData.glyph
                                    opacity: Look.soft
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: tab.modelData.text
                                    elide: Text.ElideRight
                                    font.pixelSize: Look.body
                                }
                            }
                        }
                    }
                    Item {
                        Layout.fillHeight: true
                    }
                    Btn {
                        Layout.fillWidth: true
                        text: qsTr("Standard settings")
                        tip: qsTr("Puts every setting back, except folders, highlighters and shortcuts")
                        onClicked: panel.settings.restoreAll()
                    }
                    Label {
                        Layout.leftMargin: 8
                        text: "PaperShelf " + Qt.application.version
                        font.pixelSize: Look.tiny
                        opacity: Look.faint
                    }
                }
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.topMargin: 48
                currentIndex: panel.panes.findIndex(entry => entry.id === panel.pane)

                ReadingSettings {}
                LibrarySettings {}
                HighlighterSettings {}
                NotesSettings {}
                NameSettings {
                    onLeaving: panel.close()
                }
                CitationSettings {}
                AiSettings {}
                PasswordSettings {}
                KeyboardSettings {}
            }
        }
        Label {
            anchors {
                left: parent.left
                top: parent.top
                leftMargin: 200
                topMargin: 16
            }
            text: panel.panes.find(entry => entry.id === panel.pane).text
            font.pixelSize: Look.title
            font.bold: true
        }
        IconBtn {
            anchors {
                right: parent.right
                top: parent.top
                margins: 6
            }
            glyph: "close"
            tip: qsTr("Close")
            onClicked: panel.close()
        }
    }
}
