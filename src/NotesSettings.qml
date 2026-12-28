import QtQuick

SettingsPage {
    SettingHeading {
        text: qsTr("Marking")
    }
    SettingLine {
        text: qsTr("Sign new marks as")
        detail: qsTr("Saved inside the PDF. Empty uses the name of your account.")
        Field {
            width: 200
            hint: qsTr("Your name")
            text: backend.settings.markAuthor
            onEditingFinished: backend.settings.markAuthor = text.trim()
        }
    }
    SettingToggle {
        text: qsTr("Show the colours beside a selection")
        key: "selectionPalette"
    }
    SettingToggle {
        text: qsTr("Show the notes when a mark is clicked")
        key: "openNotesOnMark"
    }
    SettingHeading {
        text: qsTr("Notes file")
    }
    SettingToggle {
        text: qsTr("Keep a Markdown copy beside each paper")
        detail: qsTr("Written to paper-notes.md whenever its marks change.")
        key: "syncNotesSidecar"
    }
    SettingToggle {
        text: qsTr("Include the version and the date")
        key: "notesShowVersion"
    }
    SettingToggle {
        text: qsTr("Include the path of the PDF")
        key: "notesShowPath"
    }
    SettingToggle {
        text: qsTr("Include when each mark was made")
        key: "notesShowTimes"
    }
    SettingToggle {
        text: qsTr("Include each colour")
        key: "notesShowColours"
    }
}
