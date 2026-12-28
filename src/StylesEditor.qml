import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ColumnLayout {
    id: editor
    property string scope: ""
    property var scopes: [""]
    readonly property var styles: backend.highlighters.styles.length > 0 ? backend.highlighters.stylesFor(scopes) : []
    property int picking: -1

    spacing: 6

    Repeater {
        model: editor.styles.length
        delegate: ColumnLayout {
            id: row
            required property int index
            readonly property var style: editor.styles[index] || ({
                    id: "",
                    colour: "#000000",
                    meaning: ""
                })
            readonly property bool own: editor.scope !== "" && editor.styles.length > 0 && backend.highlighters.overridden(style.id, editor.scope)
            Layout.fillWidth: true
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Label {
                    Layout.preferredWidth: 14
                    text: row.index < 9 ? row.index + 1 : ""
                    font.pixelSize: Look.small
                    opacity: Look.faint
                    horizontalAlignment: Text.AlignHCenter
                }
                AbstractButton {
                    id: swatch
                    objectName: "styleSwatch" + row.index
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    focusPolicy: Qt.NoFocus
                    Accessible.name: qsTr("Change the colour")
                    onClicked: editor.picking = editor.picking === row.index ? -1 : row.index
                    contentItem: Item {
                        Rectangle {
                            anchors.centerIn: parent
                            width: 24
                            height: 24
                            radius: Math.min(6, theme.radius + 2)
                            color: row.style.colour
                            border.width: editor.picking === row.index ? 2 : 1
                            border.color: editor.picking === row.index ? theme.foreground : theme.line
                        }
                    }
                    ToolTip.visible: hovered
                    ToolTip.delay: 400
                    ToolTip.text: qsTr("Change the colour")
                }
                Field {
                    objectName: "styleMeaning" + row.index
                    Layout.fillWidth: true
                    hint: qsTr("What this colour means")
                    text: row.style.meaning
                    onEditingFinished: if (text !== row.style.meaning)
                        backend.highlighters.setMeaning(row.style.id, text.trim(), editor.scope)
                }
                IconBtn {
                    visible: row.own
                    glyph: "undo"
                    tip: qsTr("Use the wider setting again")
                    onClicked: backend.highlighters.clearOverride(row.style.id, editor.scope)
                }
                IconBtn {
                    visible: editor.scope === ""
                    enabled: row.index > 0
                    glyph: "up"
                    size: 14
                    implicitWidth: 26
                    tip: qsTr("Move up")
                    onClicked: backend.highlighters.move(row.index, row.index - 1)
                }
                IconBtn {
                    visible: editor.scope === ""
                    enabled: row.index < editor.styles.length - 1
                    glyph: "down"
                    size: 14
                    implicitWidth: 26
                    tip: qsTr("Move down")
                    onClicked: backend.highlighters.move(row.index, row.index + 1)
                }
                IconBtn {
                    visible: editor.scope === ""
                    enabled: editor.styles.length > 1
                    glyph: "trash"
                    size: 15
                    implicitWidth: 28
                    tip: qsTr("Remove this highlighter")
                    onClicked: {
                        editor.picking = -1;
                        backend.highlighters.remove(row.style.id);
                    }
                }
            }

            Loader {
                Layout.fillWidth: true
                Layout.leftMargin: 22
                active: editor.picking === row.index
                visible: active
                sourceComponent: ColumnLayout {
                    id: picker
                    readonly property color colour: row.style.colour
                    function put(next) {
                        backend.highlighters.setColour(row.style.id, next, editor.scope);
                    }
                    spacing: 6
                    Flow {
                        Layout.fillWidth: true
                        spacing: 6
                        Repeater {
                            model: ["#FFD94D", "#8CDE8C", "#8CC7FF", "#FFA6BF", "#C7A8FF", "#FFB870", "#7FE3D4", "#FF8A80", "#D9E36B", "#C0C0C7"]
                            delegate: Rectangle {
                                id: preset
                                required property string modelData
                                width: 24
                                height: 24
                                radius: 12
                                color: modelData
                                border.color: theme.line
                                HoverHandler {
                                    cursorShape: Qt.PointingHandCursor
                                }
                                TapHandler {
                                    onTapped: picker.put(preset.modelData)
                                }
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Slider {
                            id: hue
                            LayoutMirroring.enabled: false
                            LayoutMirroring.childrenInherit: true
                            Layout.fillWidth: true
                            implicitHeight: 24
                            Accessible.name: qsTr("Hue")
                            value: Math.max(0, picker.colour.hsvHue)
                            onMoved: shade.restart()
                            background: Rectangle {
                                y: hue.height / 2 - 4
                                width: hue.width
                                height: 8
                                radius: 4
                                gradient: Gradient {
                                    orientation: Gradient.Horizontal
                                    GradientStop {
                                        position: 0
                                        color: "#ff6060"
                                    }
                                    GradientStop {
                                        position: 0.17
                                        color: "#ffff60"
                                    }
                                    GradientStop {
                                        position: 0.33
                                        color: "#60ff60"
                                    }
                                    GradientStop {
                                        position: 0.5
                                        color: "#60ffff"
                                    }
                                    GradientStop {
                                        position: 0.67
                                        color: "#6060ff"
                                    }
                                    GradientStop {
                                        position: 0.83
                                        color: "#ff60ff"
                                    }
                                    GradientStop {
                                        position: 1
                                        color: "#ff6060"
                                    }
                                }
                            }
                        }
                        Slider {
                            id: strength
                            LayoutMirroring.enabled: false
                            LayoutMirroring.childrenInherit: true
                            Layout.preferredWidth: 110
                            implicitHeight: 24
                            Accessible.name: qsTr("Strength")
                            value: picker.colour.hsvSaturation
                            onMoved: shade.restart()
                            background: Rectangle {
                                y: strength.height / 2 - 4
                                width: strength.width
                                height: 8
                                radius: 4
                                gradient: Gradient {
                                    orientation: Gradient.Horizontal
                                    GradientStop {
                                        position: 0
                                        color: "#ffffff"
                                    }
                                    GradientStop {
                                        position: 1
                                        color: Qt.hsva(hue.value, 1, 1, 1)
                                    }
                                }
                            }
                        }
                        Timer {
                            id: shade
                            interval: 60
                            onTriggered: picker.put(Qt.hsva(hue.value, strength.value, Math.max(0.75, picker.colour.hsvValue), 1))
                        }
                        Field {
                            Layout.preferredWidth: 88
                            hint: qsTr("Colour code")
                            text: String(picker.colour).toUpperCase()
                            validator: RegularExpressionValidator {
                                regularExpression: /#[0-9A-Fa-f]{6}/
                            }
                            onAccepted: picker.put(text)
                        }
                    }
                }
            }
        }
    }
}
