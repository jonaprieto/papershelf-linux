import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

SettingsPage {
    SettingHeading {
        text: qsTr("New entries")
    }
    SettingLine {
        text: qsTr("Kind of entry")
        detail: qsTr("Until a look-up says what the paper is.")
        ComboBox {
            width: 170
            implicitHeight: 34
            model: ["article", "inproceedings", "book", "incollection", "inbook", "report", "thesis", "online", "misc"]
            currentIndex: model.indexOf(backend.settings.bibType)
            onActivated: backend.settings.bibType = currentText
        }
    }
    SettingLine {
        text: qsTr("Fields required by")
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
            value: backend.settings.bibStandard
            onPicked: id => backend.settings.bibStandard = id
        }
    }
    SettingToggle {
        text: qsTr("Leave out the file")
        detail: qsTr("When off, each entry says where its PDF is on this computer.")
        key: "bibOmitFile"
    }
    SettingHeading {
        text: qsTr("Bibliography")
    }
    SettingLine {
        text: qsTr("Order")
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
            value: backend.settings.bibOrder
            onPicked: id => backend.settings.bibOrder = id
        }
    }
    SettingToggle {
        text: qsTr("Only complete ones")
        key: "bibCompleteOnly"
    }
    SettingToggle {
        text: qsTr("Blank line between entries")
        key: "bibBlankLines"
    }
    SettingHeading {
        text: qsTr("Layout")
    }
    SettingLine {
        text: qsTr("Values in")
        Choice {
            model: [
                {
                    id: "braces",
                    text: "{…}"
                },
                {
                    id: "quotes",
                    text: "\"…\""
                }
            ]
            value: backend.settings.bibDelimiter
            onPicked: id => backend.settings.bibDelimiter = id
        }
    }
    SettingNumber {
        text: qsTr("Break lines after this many characters")
        detail: qsTr("0 never breaks them.")
        key: "bibLineWidth"
        step: 10
    }
    SettingNumber {
        text: qsTr("Spaces before each field")
        key: "bibIndent"
    }
    SettingToggle {
        text: qsTr("Line up the equals signs")
        key: "bibAlign"
    }
    SettingToggle {
        text: qsTr("Comma after the last field")
        key: "bibTrailingComma"
    }
    SettingToggle {
        text: qsTr("Sort the fields by name")
        key: "bibSortFields"
    }
    SettingToggle {
        text: qsTr("Turn all-capitals values into lower case")
        key: "bibDropAllCaps"
    }
}
