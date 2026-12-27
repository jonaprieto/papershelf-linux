import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: rail
    property var doc: null
    property string editing: ""
    property string editingMark: ""
    property string draft: ""
    property bool waiting: false
    property string onlyStyle: ""
    property string words: ""
    readonly property bool ready: doc !== null && doc.ready
    readonly property var marks: {
        if (!ready)
            return []
        const wanted = words.toLowerCase()
        return doc.marks.filter(mark => (onlyStyle === "" || mark.styleId === onlyStyle)
            && (wanted === "" || [mark.quoted, mark.note, mark.shortId, mark.meaning, mark.author].concat(mark.replies.map(reply => reply.text)).some(text => text.toLowerCase().includes(wanted))))
    }
    signal leave

    color: theme.background

    function edit(what) {
        if (!ready || doc.selectedMark === "")
            return
        if (!doc.canMark) { win.say(doc.whyNoMarks); return }
        keep()
        const mark = doc.mark(doc.selectedMark)
        editingMark = mark.id
        draft = what === "note" ? mark.note : ""
        editing = what
    }
    function editWhenReady() { keep(); waiting = true }
    function keep() {
        if (editing !== "" && ready && doc.mark(editingMark).id !== undefined) {
            if (editing === "note")
                doc.setNote(editingMark, draft)
            else
                doc.reply(editingMark, draft)
        }
        editing = ""
        editingMark = ""
    }
    function drop() { editing = ""; editingMark = ""; draft = "" }
    function follow() {
        const row = marks.findIndex(mark => ready && mark.id === doc.selectedMark)
        list.currentIndex = row
        if (row >= 0)
            Qt.callLater(() => list.positionViewAtIndex(row, ListView.Contain))
    }

    onDocChanged: { drop(); onlyStyle = ""; words = ""; waiting = false }
    onMarksChanged: follow()
    Connections {
        target: rail.doc
        function onSelectedMarkChanged() {
            if (rail.editing !== "" && rail.doc.selectedMark !== rail.editingMark)
                rail.keep()
            rail.follow()
        }
        function onMarksWritten() {
            if (rail.waiting && rail.doc.selectedMark !== "") {
                rail.waiting = false
                rail.edit("note")
            }
        }
        function onFailed() { rail.waiting = false }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 1
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 8
            spacing: 2
            Label {
                objectName: "notesTally"
                Layout.fillWidth: true
                Layout.leftMargin: 4
                text: rail.ready ? qsTr("%Ln marks", "", rail.doc.marks.length) : ""
                font.pixelSize: 13
                font.bold: true
                elide: Text.ElideRight
            }
            IconBtn { glyph: "spark"; visible: backend.settings.aiEnabled; enabled: rail.ready && rail.doc.marks.length > 0; tip: qsTr("Ask AI about every note"); onClicked: win.run("askNotes") }
            IconBtn {
                glyph: "gear"
                tip: qsTr("More")
                onClicked: more.popup(this, 0, height)
                Menu {
                    id: more
                    MenuItem { text: qsTr("What the colours mean here"); onTriggered: win.run("meanings") }
                    MenuItem { text: qsTr("Copy as Markdown"); onTriggered: backend.copyNotes() }
                    MenuItem { text: qsTr("Export as Markdown"); onTriggered: backend.exportNotes() }
                    MenuItem { text: qsTr("Open the notes file"); enabled: backend.notesFile !== ""; onTriggered: backend.openNotesFile() }
                    MenuItem { text: qsTr("Delete every mark"); enabled: rail.ready && rail.doc.canMark && rail.doc.marks.length > 0; onTriggered: win.run("deleteAllMarks") }
                }
            }
            IconBtn { glyph: "close"; tip: qsTr("Hide the notes"); onClicked: { backend.settings.notesShown = false; rail.leave() } }
        }

        Flow {
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            spacing: 4
            visible: rail.ready && rail.doc.marks.length > 1
            Repeater {
                model: rail.ready ? rail.doc.styles.filter(style => rail.doc.marks.some(mark => mark.styleId === style.id)) : []
                delegate: AbstractButton {
                    id: chip
                    required property var modelData
                    readonly property bool on: rail.onlyStyle === modelData.id
                    height: 24
                    width: Math.min(chipRow.implicitWidth + 14, rail.width - 24)
                    focusPolicy: Qt.NoFocus
                    Accessible.name: modelData.meaning
                    onClicked: rail.onlyStyle = on ? "" : modelData.id
                    background: Rectangle { radius: Math.min(12, theme.radius + 4); color: chip.on ? theme.raised : "transparent"; border.color: chip.on ? theme.accent : theme.line }
                    contentItem: Item {
                        Row {
                            id: chipRow
                            anchors.centerIn: parent
                            spacing: 5
                            Rectangle { width: 10; height: 10; radius: 5; color: chip.modelData.colour; anchors.verticalCenter: parent.verticalCenter }
                            Label { text: (chip.modelData.meaning || qsTr("Highlight")) + "  " + rail.doc.marks.filter(mark => mark.styleId === chip.modelData.id).length; font.pixelSize: 11 }
                        }
                    }
                }
            }
        }
        Field {
            Layout.fillWidth: true
            Layout.margins: 10
            Layout.topMargin: 8
            visible: rail.ready && rail.doc.marks.length > 3
            hint: qsTr("Search the notes")
            text: rail.words
            onTextEdited: rail.words = text
            Keys.onEscapePressed: { rail.words = ""; rail.leave() }
        }

        ListView {
            id: list
            objectName: "notes"
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.fillHeight: true
            clip: true
            spacing: 8
            topMargin: 4
            bottomMargin: 12
            boundsBehavior: Flickable.StopAtBounds
            cacheBuffer: 800
            highlightMoveDuration: 0
            model: rail.marks
            ScrollBar.vertical: ScrollBar {}

            delegate: Rectangle {
                id: card
                required property int index
                required property var modelData
                readonly property bool current: rail.ready && modelData.id === rail.doc.selectedMark
                readonly property bool editingHere: rail.editing !== "" && rail.editingMark === modelData.id
                objectName: "card" + index
                width: ListView.view.width - 10
                height: body.implicitHeight + 18
                radius: Math.min(8, theme.radius)
                color: current ? theme.raised : theme.sunken
                border.color: current ? theme.accent : theme.line
                onActiveFocusChanged: if (activeFocus && slot.item) slot.item.box.forceActiveFocus()

                TapHandler { onTapped: { rail.doc.clearSelection(); rail.doc.selectedMark = card.modelData.id; rail.doc.goTo(card.modelData.page, card.modelData.rects[0].y) } onDoubleTapped: rail.edit("note") }

                Rectangle { x: 1; y: 8; width: 4; height: parent.height - 16; radius: 2; color: card.modelData.colour }

                ColumnLayout {
                    id: body
                    anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: 14; rightMargin: 10; topMargin: 9 }
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Label {
                            Layout.fillWidth: true
                            text: card.modelData.meaning !== "" ? card.modelData.meaning : card.modelData.type === "Highlight" ? qsTr("Highlight") : qsTr("Note")
                            font.pixelSize: 11
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        Label { text: "#" + card.modelData.shortId; font.pixelSize: 10; font.family: "monospace"; opacity: 0.45; TapHandler { onTapped: backend.copy("#" + card.modelData.shortId) } }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: card.modelData.quoted !== ""
                        text: card.modelData.quoted
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        maximumLineCount: card.current ? 40 : 4
                        elide: Text.ElideRight
                        font.pixelSize: 12
                        font.italic: true
                        opacity: 0.75
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: card.modelData.note !== "" && !(card.editingHere && rail.editing === "note")
                        text: card.modelData.note
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        font.pixelSize: 13
                    }
                    Repeater {
                        model: card.modelData.replies
                        delegate: ColumnLayout {
                            id: reply
                            required property int index
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.leftMargin: 10
                            spacing: 2
                            RowLayout {
                                Layout.fillWidth: true
                                Label { Layout.fillWidth: true; text: (reply.modelData.author || qsTr("Reply")) + "  " + reply.modelData.when; font.pixelSize: 10; opacity: 0.5; elide: Text.ElideRight }
                                IconBtn { glyph: "close"; size: 10; implicitWidth: 20; implicitHeight: 20; visible: card.current && rail.doc.canMark; tip: qsTr("Delete this reply"); onClicked: rail.doc.removeReply(card.modelData.id, reply.index) }
                            }
                            Label { Layout.fillWidth: true; text: reply.modelData.text; textFormat: Text.PlainText; wrapMode: Text.Wrap; font.pixelSize: 12 }
                        }
                    }
                    Loader {
                        id: slot
                        Layout.fillWidth: true
                        active: card.editingHere
                        visible: active
                        sourceComponent: ColumnLayout {
                            property alias box: box
                            spacing: 6
                            Area {
                                id: box
                                objectName: "noteBox"
                                Layout.fillWidth: true
                                Layout.minimumHeight: 64
                                hint: rail.editing === "note" ? qsTr("Write a note") : qsTr("Write a reply")
                                Component.onCompleted: { text = rail.draft; cursorPosition = length; forceActiveFocus() }
                                onVisibleChanged: if (visible) forceActiveFocus()
                                onTextChanged: rail.draft = text
                                Keys.onPressed: event => {
                                    if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) {
                                        event.accepted = true
                                        rail.keep()
                                        rail.leave()
                                    } else if (event.key === Qt.Key_Escape) {
                                        event.accepted = true
                                        rail.keep()
                                        rail.leave()
                                    }
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Label { Layout.fillWidth: true; text: qsTr("Ctrl+Enter saves"); font.pixelSize: 10; opacity: 0.5; elide: Text.ElideRight }
                                Btn { text: qsTr("Discard"); onClicked: { rail.drop(); rail.leave() } }
                                Btn { primary: true; text: qsTr("Save"); onClicked: { rail.keep(); rail.leave() } }
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: card.current && !card.editingHere && rail.doc.canMark
                        spacing: 0
                        Repeater {
                            model: rail.ready && card.current ? rail.doc.styles : []
                            delegate: AbstractButton {
                                id: dot
                                required property var modelData
                                implicitWidth: 22
                                implicitHeight: 26
                                focusPolicy: Qt.NoFocus
                                Accessible.name: modelData.meaning
                                onClicked: rail.doc.recolour(card.modelData.id, modelData.id)
                                contentItem: Item { Rectangle { anchors.centerIn: parent; width: 14; height: 14; radius: 7; color: dot.modelData.colour; border.width: card.modelData.styleId === dot.modelData.id ? 2 : 0; border.color: theme.foreground } }
                                ToolTip.visible: hovered
                                ToolTip.delay: 250
                                ToolTip.text: modelData.meaning || qsTr("No meaning yet")
                            }
                        }
                        Item { Layout.fillWidth: true }
                        IconBtn { glyph: "notes"; size: 15; implicitWidth: 28; tip: card.modelData.note !== "" ? qsTr("Edit the note") : qsTr("Write a note"); onClicked: rail.edit("note") }
                        IconBtn { glyph: "undo"; size: 15; implicitWidth: 28; tip: qsTr("Reply"); onClicked: rail.edit("reply") }
                        IconBtn { glyph: "spark"; size: 15; implicitWidth: 28; visible: backend.settings.aiEnabled; tip: qsTr("Ask AI"); onClicked: win.run("askAI") }
                        IconBtn { glyph: "trash"; size: 15; implicitWidth: 28; visible: card.modelData.removable; tip: qsTr("Delete this mark"); onClicked: rail.doc.deleteMark(card.modelData.id) }
                    }
                    Label {
                        Layout.fillWidth: true
                        font.pixelSize: 10
                        opacity: 0.5
                        elide: Text.ElideRight
                        text: translator.language && [qsTr("p. %1").arg(card.modelData.label), card.modelData.mine ? "" : card.modelData.author, isNaN(card.modelData.modified) ? "" : card.modelData.modified.toLocaleString(Qt.locale(), Locale.ShortFormat)].filter(text => text !== "").join(" · ")
                    }
                }
            }

            Label {
                anchors.centerIn: parent
                width: parent.width - 48
                visible: rail.ready && list.count === 0
                text: rail.doc && rail.doc.marks.length > 0 ? qsTr("No note matches.") : rail.doc && rail.doc.whyNoMarks !== "" ? rail.doc.whyNoMarks : qsTr("Select text in the page, then pick a colour or press a number.")
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                opacity: 0.6
                font.pixelSize: 12
            }
        }
    }
    Rectangle { anchors.left: parent.left; width: 1; height: parent.height; color: theme.line }
}
