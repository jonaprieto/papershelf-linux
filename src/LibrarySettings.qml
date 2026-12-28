import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

SettingsPage {
    SettingHeading {
        text: qsTr("Folders")
    }
    Repeater {
        model: backend.settings.sources
        delegate: SettingLine {
            id: source
            required property string modelData
            text: backend.shortPath(modelData)
            detail: backend.missingSources.includes(modelData) ? qsTr("Can't be reached now. Its papers are kept.") : ""
            IconBtn {
                glyph: "trash"
                size: 15
                tip: qsTr("Remove from the library")
                onClicked: backend.removeSource(source.modelData)
            }
        }
    }
    Label {
        Layout.fillWidth: true
        visible: backend.settings.sources.length === 0
        text: qsTr("No folders yet.")
        opacity: Look.muted
        font.pixelSize: Look.body
    }
    RowLayout {
        Btn {
            primary: true
            text: qsTr("Add a folder")
            onClicked: backend.pickFolder()
        }
        Btn {
            text: qsTr("Read them again")
            onClicked: backend.rescan()
        }
    }
    SettingHeading {
        text: qsTr("What is read")
    }
    SettingToggle {
        text: qsTr("Notice new and changed papers")
        key: "watchSources"
    }
    SettingToggle {
        text: qsTr("Say when a new file is a copy of one you have")
        key: "tellDuplicates"
    }
    SettingToggle {
        text: qsTr("Skip what .gitignore skips")
        key: "followIgnore"
    }
    SettingToggle {
        text: qsTr("Search inside the papers")
        detail: qsTr("%Ln papers can be searched now.", "", backend.textCount)
        key: "indexText"
    }
    SettingNumber {
        text: qsTr("“Recently added” covers this many days")
        key: "recentDays"
    }
    SettingHeading {
        text: qsTr("Covers")
    }
    SettingNumber {
        text: qsTr("Cover size")
        key: "coverWidth"
        step: 10
    }
    SettingLine {
        text: qsTr("Saved covers")
        Btn {
            text: qsTr("Remove them")
            onClicked: backend.clearCovers()
        }
    }
}
