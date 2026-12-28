import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

SettingsPage {
    Hint {
        text: qsTr("The number is the key that marks with it. A PDF stores only the colour, and PaperShelf looks up its meaning here. A paper or a folder can have its own meanings, from the menu of its notes.")
    }
    StylesEditor {
        Layout.fillWidth: true
        Layout.topMargin: 8
    }
    RowLayout {
        Layout.topMargin: 8
        Btn {
            objectName: "addStyle"
            primary: true
            text: qsTr("Add a highlighter")
            onClicked: backend.highlighters.add()
        }
        Btn {
            text: qsTr("Standard highlighters")
            tip: qsTr("Also forgets the meanings of folders and papers")
            onClicked: win.confirm(qsTr("Go back to the five standard highlighters? This also forgets the meanings you gave to folders and papers."), qsTr("Go back"), () => backend.highlighters.reset())
        }
    }
    Label {
        Layout.fillWidth: true
        visible: text !== ""
        text: backend.highlighters.error
        wrapMode: Text.Wrap
        color: theme.colors.red || theme.accent
        font.pixelSize: Look.text
    }
    SettingHeading {
        text: qsTr("Marks from other programs")
    }
    SettingToggle {
        text: qsTr("Give similar colours a meaning")
        detail: qsTr("When off, only the exact colour counts.")
        key: "labelForeignMarks"
    }
}
