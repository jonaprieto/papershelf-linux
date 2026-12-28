import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Panel {
    id: panel
    property string pane: "reading"
    readonly property var settings: backend.settings
    readonly property var panes: [
        {
            id: "reading",
            text: qsTr("Reading"),
            glyph: "book"
        },
        {
            id: "library",
            text: qsTr("Library"),
            glyph: "folder"
        },
        {
            id: "highlighters",
            text: qsTr("Highlighters"),
            glyph: "pen"
        },
        {
            id: "notes",
            text: qsTr("Marks and notes"),
            glyph: "notes"
        },
        {
            id: "names",
            text: qsTr("File names"),
            glyph: "rename"
        },
        {
            id: "citations",
            text: qsTr("Citations"),
            glyph: "quote"
        },
        {
            id: "ai",
            text: qsTr("AI"),
            glyph: "spark"
        },
        {
            id: "passwords",
            text: qsTr("Passwords"),
            glyph: "alert"
        },
        {
            id: "keyboard",
            text: qsTr("Keyboard"),
            glyph: "list"
        }
    ]

    anchors.centerIn: Overlay.overlay
    width: Math.min(860, parent.width - 32)
    height: Math.min(640, parent.height - 32)
    padding: 0
    onOpened: backend.assistant.agent.refresh()

    component Heading: Label {
        Layout.topMargin: 10
        font.pixelSize: 11
        font.bold: true
        opacity: 0.55
    }
    component Line: RowLayout {
        id: line
        property string text: ""
        property string detail: ""
        default property alias control: holder.data
        Layout.fillWidth: true
        Layout.minimumHeight: 34
        spacing: 16
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 1
            Label {
                Layout.fillWidth: true
                text: line.text
                wrapMode: Text.Wrap
                font.pixelSize: 13
            }
            Label {
                Layout.fillWidth: true
                visible: text !== ""
                text: line.detail
                wrapMode: Text.Wrap
                font.pixelSize: 11
                opacity: 0.6
            }
        }
        Row {
            id: holder
            Layout.alignment: Qt.AlignVCenter
            spacing: 6
        }
    }
    component Toggle: Line {
        id: toggle
        property string key: ""
        Switch {
            objectName: "toggle-" + toggle.key
            implicitHeight: 30
            focusPolicy: Qt.NoFocus
            Accessible.name: toggle.text
            checked: panel.settings[toggle.key]
            onToggled: panel.settings[toggle.key] = checked
        }
    }
    component Number: Line {
        id: number
        property string key: ""
        property int step: 1
        IconBtn {
            glyph: "minus"
            size: 14
            tip: qsTr("Less")
            onClicked: panel.settings[number.key] = panel.settings[number.key] - number.step
        }
        Field {
            width: 78
            horizontalAlignment: Text.AlignHCenter
            text: panel.settings[number.key]
            validator: IntValidator {}
            onEditingFinished: {
                panel.settings[number.key] = parseInt(text) || 0;
                text = Qt.binding(() => panel.settings[number.key]);
            }
        }
        IconBtn {
            glyph: "plus"
            size: 14
            tip: qsTr("More")
            onClicked: panel.settings[number.key] = panel.settings[number.key] + number.step
        }
    }
    component Page: Flickable {
        id: page
        default property alias content: column.data
        clip: true
        contentHeight: column.implicitHeight + 40
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        ColumnLayout {
            id: column
            x: 20
            y: 0
            width: page.width - 44
            spacing: 4
        }
    }

    contentItem: Item {
        LayoutMirroring.enabled: panel.rightToLeft
        LayoutMirroring.childrenInherit: true
        RowLayout {
            anchors.fill: parent
            spacing: 0

            Rectangle {
                Layout.fillHeight: true
                Layout.preferredWidth: 180
                color: theme.sunken
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 2
                    Label {
                        Layout.margins: 8
                        text: qsTr("Settings")
                        font.pixelSize: 16
                        font.bold: true
                    }
                    Repeater {
                        model: panel.panes
                        delegate: AbstractButton {
                            id: tab
                            required property var modelData
                            objectName: "pane-" + modelData.id
                            Layout.fillWidth: true
                            implicitHeight: 32
                            focusPolicy: Qt.NoFocus
                            Accessible.name: modelData.text
                            onClicked: panel.pane = modelData.id
                            background: Rectangle {
                                radius: Math.min(4, theme.radius)
                                color: panel.pane === tab.modelData.id ? theme.accent : theme.foreground
                                opacity: panel.pane === tab.modelData.id ? 0.18 : tab.hovered ? 0.07 : 0
                            }
                            contentItem: RowLayout {
                                spacing: 8
                                Glyph {
                                    Layout.leftMargin: 8
                                    Layout.preferredWidth: 15
                                    Layout.preferredHeight: 15
                                    name: tab.modelData.glyph
                                    opacity: 0.8
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: tab.modelData.text
                                    elide: Text.ElideRight
                                    font.pixelSize: 13
                                }
                            }
                        }
                    }
                    Item {
                        Layout.fillHeight: true
                    }
                    Btn {
                        Layout.fillWidth: true
                        text: qsTr("Standard settings")
                        tip: qsTr("Puts every setting back, except folders, highlighters and shortcuts")
                        onClicked: panel.settings.restoreAll()
                    }
                    Label {
                        Layout.leftMargin: 8
                        text: "PaperShelf " + Qt.application.version
                        font.pixelSize: 10
                        opacity: 0.45
                    }
                }
            }

            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.topMargin: 48
                currentIndex: panel.panes.findIndex(entry => entry.id === panel.pane)

                Page {
                    Heading {
                        text: qsTr("Pages")
                    }
                    Line {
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
                            value: panel.settings.pageFit
                            onPicked: id => panel.settings.pageFit = id
                        }
                    }
                    Line {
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
                            value: panel.settings.pageColour
                            onPicked: id => panel.settings.pageColour = id
                        }
                    }
                    Number {
                        text: qsTr("Space between pages")
                        key: "pageGap"
                        step: 4
                    }
                    Toggle {
                        text: qsTr("Left and right turn pages")
                        detail: qsTr("When off, they move the page sideways.")
                        key: "leftRightTurnsPages"
                    }
                    Heading {
                        text: qsTr("Remembering")
                    }
                    Toggle {
                        text: qsTr("Continue at the last page")
                        key: "rememberPage"
                    }
                    Toggle {
                        text: qsTr("Open the same tabs again")
                        key: "restoreTabs"
                    }
                    Toggle {
                        text: qsTr("Read a paper again when another program changes it")
                        key: "reloadChanged"
                    }
                    Heading {
                        text: qsTr("Speed")
                    }
                    Number {
                        text: qsTr("Pages drawn at once")
                        detail: qsTr("Takes effect the next time PaperShelf starts.")
                        key: "renderThreads"
                    }
                }
                Page {
                    Heading {
                        text: qsTr("Folders")
                    }
                    Repeater {
                        model: panel.settings.sources
                        delegate: Line {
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
                        visible: panel.settings.sources.length === 0
                        text: qsTr("No folders yet.")
                        opacity: 0.6
                        font.pixelSize: 13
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
                    Heading {
                        text: qsTr("What is read")
                    }
                    Toggle {
                        text: qsTr("Notice new and changed papers")
                        key: "watchSources"
                    }
                    Toggle {
                        text: qsTr("Say when a new file is a copy of one you have")
                        key: "tellDuplicates"
                    }
                    Toggle {
                        text: qsTr("Skip what .gitignore skips")
                        key: "followIgnore"
                    }
                    Toggle {
                        text: qsTr("Search inside the papers")
                        detail: qsTr("%Ln papers can be searched now.", "", backend.textCount)
                        key: "indexText"
                    }
                    Number {
                        text: qsTr("“Recently added” covers this many days")
                        key: "recentDays"
                    }
                    Heading {
                        text: qsTr("Covers")
                    }
                    Number {
                        text: qsTr("Cover size")
                        key: "coverWidth"
                        step: 10
                    }
                    Line {
                        text: qsTr("Saved covers")
                        Btn {
                            text: qsTr("Remove them")
                            onClicked: backend.clearCovers()
                        }
                    }
                }
                Page {
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 12
                        opacity: 0.65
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
                        font.pixelSize: 12
                    }
                    Heading {
                        text: qsTr("Marks from other programs")
                    }
                    Toggle {
                        text: qsTr("Give similar colours a meaning")
                        detail: qsTr("When off, only the exact colour counts.")
                        key: "labelForeignMarks"
                    }
                }
                Page {
                    Heading {
                        text: qsTr("Marking")
                    }
                    Line {
                        text: qsTr("Sign new marks as")
                        detail: qsTr("Saved inside the PDF. Empty uses the name of your account.")
                        Field {
                            width: 200
                            hint: qsTr("Your name")
                            text: panel.settings.markAuthor
                            onEditingFinished: panel.settings.markAuthor = text.trim()
                        }
                    }
                    Toggle {
                        text: qsTr("Show the colours beside a selection")
                        key: "selectionPalette"
                    }
                    Toggle {
                        text: qsTr("Show the notes when a mark is clicked")
                        key: "openNotesOnMark"
                    }
                    Heading {
                        text: qsTr("Notes file")
                    }
                    Toggle {
                        text: qsTr("Keep a Markdown copy beside each paper")
                        detail: qsTr("Written to paper-notes.md whenever its marks change.")
                        key: "syncNotesSidecar"
                    }
                    Toggle {
                        text: qsTr("Include the version and the date")
                        key: "notesShowVersion"
                    }
                    Toggle {
                        text: qsTr("Include the path of the PDF")
                        key: "notesShowPath"
                    }
                    Toggle {
                        text: qsTr("Include when each mark was made")
                        key: "notesShowTimes"
                    }
                    Toggle {
                        text: qsTr("Include each colour")
                        key: "notesShowColours"
                    }
                }
                Page {
                    PatternField {
                        Layout.fillWidth: true
                    }
                    Heading {
                        text: qsTr("With your papers")
                    }
                    Repeater {
                        model: {
                            const s = panel.settings;
                            const watched = [backend.shelf.total, s.namePattern, s.nameLetters, s.nameSeparator, s.nameNoSymbols, s.nameNoAccents, s.nameAscii, s.nameNoArticles, s.nameLongest, s.nameFolderDate, s.nameMetadataDate, s.nameFileDate];
                            return panel.pane === "names" && watched ? backend.renames.sample(3) : [];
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
                                font.pixelSize: 13
                            }
                            Label {
                                Layout.fillWidth: true
                                Layout.bottomMargin: 4
                                text: sample.modelData.was
                                elide: Text.ElideMiddle
                                font.pixelSize: 11
                                opacity: 0.55
                            }
                        }
                    }
                    Btn {
                        text: qsTr("Rename the papers listed")
                        onClicked: {
                            panel.close();
                            win.run("renameListed");
                        }
                    }
                    Heading {
                        text: qsTr("Look")
                    }
                    Line {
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
                            value: panel.settings.nameLetters
                            onPicked: id => panel.settings.nameLetters = id
                        }
                    }
                    Line {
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
                            value: panel.settings.nameSeparator
                            onPicked: id => panel.settings.nameSeparator = id
                        }
                    }
                    Toggle {
                        text: qsTr("Leave out symbols")
                        detail: qsTr("Keeps letters and numbers only.")
                        key: "nameNoSymbols"
                    }
                    Toggle {
                        text: qsTr("Leave out accents")
                        key: "nameNoAccents"
                    }
                    Toggle {
                        text: qsTr("Plain ASCII only")
                        detail: qsTr("Letters outside it become a break.")
                        key: "nameAscii"
                    }
                    Toggle {
                        text: qsTr("Leave out a first article")
                        detail: qsTr("The, el, la, le, der and the like.")
                        key: "nameNoArticles"
                    }
                    Number {
                        text: qsTr("Longest name, in characters")
                        detail: qsTr("0 sets no limit. Names are cut between words.")
                        key: "nameLongest"
                        step: 10
                    }
                    Heading {
                        text: qsTr("When the name has no date")
                    }
                    Toggle {
                        text: qsTr("Use the folder's")
                        key: "nameFolderDate"
                    }
                    Toggle {
                        text: qsTr("Use the year in the PDF")
                        detail: qsTr("Often the year the file was made, not the paper's.")
                        key: "nameMetadataDate"
                    }
                    Toggle {
                        text: qsTr("Use the day the file changed")
                        key: "nameFileDate"
                    }
                }
                Page {
                    Heading {
                        text: qsTr("New entries")
                    }
                    Line {
                        text: qsTr("Kind of entry")
                        detail: qsTr("Until a look-up says what the paper is.")
                        ComboBox {
                            width: 170
                            implicitHeight: 34
                            model: ["article", "inproceedings", "book", "incollection", "inbook", "report", "thesis", "online", "misc"]
                            currentIndex: model.indexOf(panel.settings.bibType)
                            onActivated: panel.settings.bibType = currentText
                        }
                    }
                    Line {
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
                            value: panel.settings.bibStandard
                            onPicked: id => panel.settings.bibStandard = id
                        }
                    }
                    Toggle {
                        text: qsTr("Leave out the file")
                        detail: qsTr("When off, each entry says where its PDF is on this computer.")
                        key: "bibOmitFile"
                    }
                    Heading {
                        text: qsTr("Bibliography")
                    }
                    Line {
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
                            value: panel.settings.bibOrder
                            onPicked: id => panel.settings.bibOrder = id
                        }
                    }
                    Toggle {
                        text: qsTr("Only complete ones")
                        key: "bibCompleteOnly"
                    }
                    Toggle {
                        text: qsTr("Blank line between entries")
                        key: "bibBlankLines"
                    }
                    Heading {
                        text: qsTr("Layout")
                    }
                    Line {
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
                            value: panel.settings.bibDelimiter
                            onPicked: id => panel.settings.bibDelimiter = id
                        }
                    }
                    Number {
                        text: qsTr("Break lines after this many characters")
                        detail: qsTr("0 never breaks them.")
                        key: "bibLineWidth"
                        step: 10
                    }
                    Number {
                        text: qsTr("Spaces before each field")
                        key: "bibIndent"
                    }
                    Toggle {
                        text: qsTr("Line up the equals signs")
                        key: "bibAlign"
                    }
                    Toggle {
                        text: qsTr("Comma after the last field")
                        key: "bibTrailingComma"
                    }
                    Toggle {
                        text: qsTr("Sort the fields by name")
                        key: "bibSortFields"
                    }
                    Toggle {
                        text: qsTr("Turn all-capitals values into lower case")
                        key: "bibDropAllCaps"
                    }
                }
                Page {
                    Toggle {
                        text: qsTr("Use AI")
                        detail: qsTr("Nothing is sent until you press Send.")
                        key: "aiEnabled"
                    }
                    Heading {
                        text: qsTr("Who answers")
                    }
                    Line {
                        text: qsTr("Agent")
                        detail: backend.assistant.agent.problem !== "" ? backend.assistant.agent.problem : panel.settings.aiAgent === "default" ? qsTr("Omarchy's default agent now is %1.").arg(backend.assistant.agent.name) : ""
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
                            value: panel.settings.aiAgent
                            onPicked: id => panel.settings.aiAgent = id
                        }
                    }
                    Repeater {
                        model: backend.assistant.agent.accounts.filter(account => account.provider === backend.assistant.agent.kind)
                        delegate: Label {
                            required property var modelData
                            Layout.fillWidth: true
                            font.pixelSize: 12
                            opacity: 0.65
                            wrapMode: Text.Wrap
                            text: modelData.signedIn ? qsTr("Uses the account active in Omarchy: %1.").arg(modelData.plan) : qsTr("The account active in Omarchy is not signed in.")
                        }
                    }
                    Line {
                        text: qsTr("Model")
                        detail: qsTr("Empty uses the agent's own choice.")
                        Field {
                            width: 220
                            hint: qsTr("Model name")
                            text: panel.settings.aiModel
                            onEditingFinished: panel.settings.aiModel = text.trim()
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 12
                        opacity: 0.65
                        text: qsTr("PaperShelf uses the sign-in Omarchy already has and keeps no keys. The agent gets no tools, so a paper can't make it touch your files.")
                    }
                    Heading {
                        text: qsTr("Agents that use the library")
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 12
                        opacity: 0.65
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
                        delegate: Line {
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
                    Toggle {
                        text: qsTr("Let agents rename files")
                        detail: qsTr("The agent has to show the new names first. You can undo each renaming in the library.")
                        key: "agentsRename"
                    }
                    Heading {
                        text: qsTr("Questions")
                    }
                    Line {
                        text: qsTr("First question offered")
                        Field {
                            width: 280
                            hint: qsTr("Depends on what you ask about")
                            text: panel.settings.aiQuestion
                            onEditingFinished: panel.settings.aiQuestion = text.trim()
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        Layout.topMargin: 6
                        text: qsTr("Instructions for the agent")
                        font.pixelSize: 13
                    }
                    Area {
                        id: rules
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.max(90, implicitHeight)
                        font.pixelSize: 12
                        text: panel.settings.aiInstructions
                        hint: backend.assistant.agent.standardInstructions()
                        onEditingFinished: panel.settings.aiInstructions = text.trim()
                    }
                    Number {
                        text: qsTr("Longest text to send, in characters")
                        key: "aiTextLimit"
                        step: 10000
                    }
                    Number {
                        text: qsTr("Seconds to wait for an answer")
                        key: "aiTimeout"
                        step: 30
                    }
                }
                Page {
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 12
                        opacity: 0.65
                        text: qsTr("PaperShelf tries these on every paper that asks for a password. They are kept in the system keyring, never in a file.")
                    }
                    Repeater {
                        model: backend.keyring.passwords
                        delegate: Line {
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
                Item {
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 20
                        anchors.topMargin: 0
                        KeyList {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            editable: true
                        }
                        Btn {
                            text: qsTr("Standard shortcuts")
                            onClicked: backend.commands.restoreAll()
                        }
                    }
                }
            }
        }
        Label {
            anchors {
                left: parent.left
                top: parent.top
                leftMargin: 200
                topMargin: 16
            }
            text: panel.panes.find(entry => entry.id === panel.pane).text
            font.pixelSize: 16
            font.bold: true
        }
        IconBtn {
            anchors {
                right: parent.right
                top: parent.top
                margins: 6
            }
            glyph: "close"
            tip: qsTr("Close")
            onClicked: panel.close()
        }
    }
}
