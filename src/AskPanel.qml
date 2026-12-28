import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Panel {
    id: panel
    property bool sourceShown: false
    readonly property var agent: backend.assistant.agent
    readonly property var question: backend.assistant.question
    readonly property string kind: question.kind || ""

    function ask(kind) {
        sourceShown = kind === "selection";
        backend.assistant.prepareQuestion(kind);
        if (backend.assistant.question.kind !== kind)
            return;
        box.text = backend.settings.aiQuestion !== "" ? backend.settings.aiQuestion : kind === "selection" ? qsTr("Explain this passage, and separate what it states from your own reading.") : kind === "notes" ? qsTr("Sum up my notes, and list the questions I left open.") : qsTr("What does this paper claim, and how does it support it?");
        open();
        agent.refresh();
        box.forceActiveFocus();
        box.selectAll();
    }
    function send() {
        if (!agent.running && !question.waiting && question.source !== "" && box.text.trim() !== "")
            agent.ask(box.text, question.source);
    }

    anchors.centerIn: Overlay.overlay
    width: Math.min(680, parent.width - 40)
    height: Math.min(implicitContentHeight + 40, parent.height - 40)
    closePolicy: Popup.CloseOnEscape
    onClosed: agent.stop()

    contentItem: ColumnLayout {
        spacing: 10
        LayoutMirroring.enabled: panel.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                font.pixelSize: 17
                font.bold: true
                elide: Text.ElideRight
                text: panel.kind === "notes" ? qsTr("Ask %1 about your notes").arg(panel.agent.name) : panel.kind === "paper" ? qsTr("Ask %1 about this paper").arg(panel.agent.name) : qsTr("Ask %1 about this passage").arg(panel.agent.name)
            }
            IconBtn {
                glyph: "gear"
                tip: qsTr("AI settings")
                onClicked: {
                    panel.close();
                    win.openSettings("ai");
                }
            }
            IconBtn {
                glyph: "close"
                tip: qsTr("Close")
                onClicked: panel.close()
            }
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(110, Math.max(60, box.implicitHeight))
            Area {
                id: box
                objectName: "questionBox"
                hint: qsTr("Your question")
                Keys.onPressed: event => {
                    if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && !(event.modifiers & Qt.ShiftModifier)) {
                        event.accepted = true;
                        panel.send();
                    }
                }
            }
        }

        AbstractButton {
            Layout.fillWidth: true
            focusPolicy: Qt.NoFocus
            Accessible.name: qsTr("Show what will be sent")
            onClicked: panel.sourceShown = !panel.sourceShown
            contentItem: RowLayout {
                spacing: 6
                Glyph {
                    name: "chevron"
                    Layout.preferredWidth: 12
                    Layout.preferredHeight: 12
                    rotation: panel.sourceShown ? 90 : 0
                    opacity: 0.7
                }
                Label {
                    Layout.fillWidth: true
                    font.pixelSize: 12
                    opacity: 0.7
                    wrapMode: Text.Wrap
                    text: panel.question.waiting ? qsTr("Reading the paper") : panel.question.source === "" ? qsTr("This paper has no text to send.") : (panel.question.clipped ? qsTr("Sends the first %1 characters to %2. The rest is left out.") : qsTr("Sends these %1 characters to %2.")).arg((panel.question.source || "").length.toLocaleString(Qt.locale(), 'f', 0)).arg(panel.agent.name)
                }
            }
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: 110
            visible: panel.sourceShown && (panel.question.source || "") !== ""
            Area {
                readOnly: true
                font.pixelSize: 11
                textFormat: TextEdit.PlainText
                text: (panel.question.source || "").substring(0, 20000)
            }
        }

        Label {
            Layout.fillWidth: true
            visible: text !== ""
            text: panel.agent.error !== "" ? panel.agent.error : panel.agent.problem
            color: theme.colors.red || theme.accent
            wrapMode: Text.Wrap
            font.pixelSize: 12
        }

        ScrollView {
            id: answerView
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: 260
            visible: panel.agent.answer !== "" || panel.agent.running
            Area {
                objectName: "answerBox"
                readOnly: true
                textFormat: TextEdit.PlainText
                text: panel.agent.answer
                hint: qsTr("Waiting for %1").arg(panel.agent.name)
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            BusyIndicator {
                visible: panel.agent.running
                running: visible
                implicitWidth: 24
                implicitHeight: 24
                padding: 0
            }
            Item {
                Layout.fillWidth: true
            }
            Btn {
                visible: panel.agent.answer !== "" && !panel.agent.running
                text: qsTr("Copy the answer")
                onClicked: backend.copy(panel.agent.answer)
            }
            Btn {
                visible: panel.agent.answer !== "" && !panel.agent.running && (panel.question.markId || "") !== "" && backend.tabs.current !== null && backend.tabs.current.canMark
                text: qsTr("Keep as a reply")
                tip: qsTr("Saves the answer in the mark's note, signed %1").arg(panel.agent.name)
                onClicked: {
                    backend.assistant.keepAnswer();
                    panel.close();
                }
            }
            Btn {
                visible: panel.agent.running
                text: qsTr("Stop")
                onClicked: panel.agent.stop()
            }
            Btn {
                objectName: "send"
                visible: !panel.agent.running
                primary: true
                enabled: !panel.question.waiting && (panel.question.source || "") !== "" && panel.agent.problem === ""
                text: panel.agent.answer !== "" ? qsTr("Ask again") : qsTr("Send")
                onClicked: panel.send()
            }
        }
    }
}
