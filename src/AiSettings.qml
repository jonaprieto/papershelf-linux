import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

SettingsPage {
    SettingToggle {
        text: qsTr("Use AI")
        detail: qsTr("Nothing is sent until you press Send.")
        key: "aiEnabled"
    }
    SettingHeading {
        text: qsTr("Who answers")
    }
    SettingLine {
        text: qsTr("Agent")
        detail: backend.assistant.agent.problem !== "" ? backend.assistant.agent.problem : backend.settings.aiAgent === "default" ? qsTr("Omarchy's default agent now is %1.").arg(backend.assistant.agent.name) : ""
        Choice {
            model: [
                {
                    id: "default",
                    text: qsTr("Omarchy's")
                },
                {
                    id: "claude",
                    text: "Claude"
                },
                {
                    id: "codex",
                    text: "Codex"
                },
                {
                    id: "pi",
                    text: "Pi"
                },
                {
                    id: "local",
                    text: qsTr("Local")
                }
            ]
            value: backend.settings.aiAgent
            onPicked: id => backend.settings.aiAgent = id
        }
    }
    Repeater {
        model: backend.assistant.agent.accounts.filter(account => account.provider === backend.assistant.agent.kind)
        delegate: Hint {
            required property var modelData
            text: modelData.signedIn ? qsTr("Uses the account active in Omarchy: %1.").arg(modelData.plan) : qsTr("The account active in Omarchy is not signed in.")
        }
    }
    SettingLine {
        text: qsTr("Model")
        detail: qsTr("Empty uses the agent's own choice.")
        Field {
            width: 220
            hint: qsTr("Model name")
            text: backend.settings.aiModel
            onEditingFinished: backend.settings.aiModel = text.trim()
        }
    }
    Hint {
        text: qsTr("PaperShelf uses the sign-in Omarchy already has and keeps no keys. The agent gets no tools, so a paper can't make it touch your files.")
    }
    SettingHeading {
        text: qsTr("Agents that use the library")
    }
    Hint {
        text: qsTr("An agent connected here can search and read your papers, and add, change and remove highlights, notes and bookmarks. Its marks carry its name. Run the command once in a terminal.")
    }
    Repeater {
        model: [
            {
                name: "Codex",
                command: backend.connectCommand("codex")
            },
            {
                name: "Claude",
                command: backend.connectCommand("claude")
            }
        ]
        delegate: SettingLine {
            required property var modelData
            text: modelData.name
            detail: modelData.command
            Btn {
                objectName: "connect" + modelData.name
                text: qsTr("Copy")
                onClicked: backend.copy(modelData.command)
            }
        }
    }
    SettingToggle {
        text: qsTr("Let agents rename files")
        detail: qsTr("The agent has to show the new names first. You can undo each renaming in the library.")
        key: "agentsRename"
    }
    SettingHeading {
        text: qsTr("Questions")
    }
    SettingLine {
        text: qsTr("First question offered")
        Field {
            width: 280
            hint: qsTr("Depends on what you ask about")
            text: backend.settings.aiQuestion
            onEditingFinished: backend.settings.aiQuestion = text.trim()
        }
    }
    Label {
        Layout.fillWidth: true
        Layout.topMargin: 6
        text: qsTr("Instructions for the agent")
        font.pixelSize: Look.body
    }
    Area {
        id: rules
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(90, implicitHeight)
        font.pixelSize: Look.text
        text: backend.settings.aiInstructions
        hint: backend.assistant.agent.standardInstructions()
        onEditingFinished: backend.settings.aiInstructions = text.trim()
    }
    SettingNumber {
        text: qsTr("Longest text to send, in characters")
        key: "aiTextLimit"
        step: 10000
    }
    SettingNumber {
        text: qsTr("Seconds to wait for an answer")
        key: "aiTimeout"
        step: 30
    }
}
