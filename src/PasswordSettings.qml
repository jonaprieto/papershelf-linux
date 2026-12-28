import QtQuick
import QtQuick.Layouts

SettingsPage {
    Hint {
        text: qsTr("PaperShelf tries these on every paper that asks for a password. They are kept in the system keyring, never in a file.")
    }
    Repeater {
        model: backend.keyring.passwords
        delegate: SettingLine {
            id: secret
            required property int index
            required property string modelData
            property bool shown: false
            text: shown ? modelData : "•".repeat(Math.min(12, modelData.length))
            Btn {
                text: secret.shown ? qsTr("Hide") : qsTr("Show")
                onClicked: secret.shown = !secret.shown
            }
            IconBtn {
                glyph: "trash"
                size: 15
                tip: qsTr("Forget this password")
                onClicked: backend.keyring.remove(secret.index)
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 8
        Field {
            id: fresh
            Layout.fillWidth: true
            Layout.maximumWidth: 280
            echoMode: TextInput.Password
            hint: qsTr("New password")
            onAccepted: {
                backend.keyring.add(text, true);
                text = "";
            }
        }
        Btn {
            primary: true
            enabled: fresh.text !== ""
            text: qsTr("Add")
            onClicked: {
                backend.keyring.add(fresh.text, true);
                fresh.text = "";
            }
        }
    }
}
