import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

SettingsPage {
    id: page
    signal leaving

    PatternField {
        Layout.fillWidth: true
    }
    SettingHeading {
        text: qsTr("With your papers")
    }
    Repeater {
        model: {
            const s = backend.settings;
            const watched = [backend.shelf.total, s.namePattern, s.nameLetters, s.nameSeparator, s.nameNoSymbols, s.nameNoAccents, s.nameAscii, s.nameNoArticles, s.nameLongest, s.nameFolderDate, s.nameMetadataDate, s.nameFileDate];
            return page.visible && watched ? backend.renames.sample(3) : [];
        }
        delegate: ColumnLayout {
            id: sample
            required property var modelData
            Layout.fillWidth: true
            spacing: 0
            Label {
                objectName: "sample"
                Layout.fillWidth: true
                text: sample.modelData.name
                elide: Text.ElideMiddle
                font.pixelSize: Look.body
            }
            Label {
                Layout.fillWidth: true
                Layout.bottomMargin: 4
                text: sample.modelData.was
                elide: Text.ElideMiddle
                font.pixelSize: Look.small
                opacity: Look.muted
            }
        }
    }
    Btn {
        text: qsTr("Rename the papers listed")
        onClicked: {
            page.leaving();
            win.run("renameListed");
        }
    }
    SettingHeading {
        text: qsTr("Look")
    }
    SettingLine {
        text: qsTr("Letters")
        Choice {
            model: [
                {
                    id: "lower",
                    text: qsTr("lower case")
                },
                {
                    id: "keep",
                    text: qsTr("As they are")
                },
                {
                    id: "upper",
                    text: qsTr("UPPER CASE")
                }
            ]
            value: backend.settings.nameLetters
            onPicked: id => backend.settings.nameLetters = id
        }
    }
    SettingLine {
        text: qsTr("Between words")
        Choice {
            model: [
                {
                    id: "keep",
                    text: qsTr("- or _")
                },
                {
                    id: "dash",
                    text: "-"
                },
                {
                    id: "underscore",
                    text: "_"
                },
                {
                    id: "space",
                    text: qsTr("Space")
                }
            ]
            value: backend.settings.nameSeparator
            onPicked: id => backend.settings.nameSeparator = id
        }
    }
    SettingToggle {
        text: qsTr("Leave out symbols")
        detail: qsTr("Keeps letters and numbers only.")
        key: "nameNoSymbols"
    }
    SettingToggle {
        text: qsTr("Leave out accents")
        key: "nameNoAccents"
    }
    SettingToggle {
        text: qsTr("Plain ASCII only")
        detail: qsTr("Letters outside it become a break.")
        key: "nameAscii"
    }
    SettingToggle {
        text: qsTr("Leave out a first article")
        detail: qsTr("The, el, la, le, der and the like.")
        key: "nameNoArticles"
    }
    SettingNumber {
        text: qsTr("Longest name, in characters")
        detail: qsTr("0 sets no limit. Names are cut between words.")
        key: "nameLongest"
        step: 10
    }
    SettingHeading {
        text: qsTr("When the name has no date")
    }
    SettingToggle {
        text: qsTr("Use the folder's")
        key: "nameFolderDate"
    }
    SettingToggle {
        text: qsTr("Use the year in the PDF")
        detail: qsTr("Often the year the file was made, not the paper's.")
        key: "nameMetadataDate"
    }
    SettingToggle {
        text: qsTr("Use the day the file changed")
        key: "nameFileDate"
    }
}
