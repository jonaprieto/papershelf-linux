import QtQuick

SettingsPage {
    SettingHeading {
        text: qsTr("Pages")
    }
    SettingLine {
        text: qsTr("New papers open at")
        Choice {
            model: [
                {
                    id: "width",
                    text: qsTr("Width")
                },
                {
                    id: "page",
                    text: qsTr("Whole page")
                },
                {
                    id: "actual",
                    text: qsTr("Actual size")
                }
            ]
            value: backend.settings.pageFit
            onPicked: id => backend.settings.pageFit = id
        }
    }
    SettingLine {
        text: qsTr("Page colour")
        Choice {
            model: [
                {
                    id: "normal",
                    text: qsTr("Normal")
                },
                {
                    id: "sepia",
                    text: qsTr("Sepia")
                },
                {
                    id: "tint",
                    text: qsTr("Dark tint")
                },
                {
                    id: "night",
                    text: qsTr("White on black")
                }
            ]
            value: backend.settings.pageColour
            onPicked: id => backend.settings.pageColour = id
        }
    }
    SettingNumber {
        text: qsTr("Space between pages")
        key: "pageGap"
        step: 4
    }
    SettingToggle {
        text: qsTr("Left and right turn pages")
        detail: qsTr("When off, they move the page sideways.")
        key: "leftRightTurnsPages"
    }
    SettingHeading {
        text: qsTr("Remembering")
    }
    SettingToggle {
        text: qsTr("Continue at the last page")
        key: "rememberPage"
    }
    SettingToggle {
        text: qsTr("Open the same tabs again")
        key: "restoreTabs"
    }
    SettingToggle {
        text: qsTr("Read a paper again when another program changes it")
        key: "reloadChanged"
    }
    SettingHeading {
        text: qsTr("Speed")
    }
    SettingNumber {
        text: qsTr("Pages drawn at once")
        detail: qsTr("Takes effect the next time PaperShelf starts.")
        key: "renderThreads"
    }
}
