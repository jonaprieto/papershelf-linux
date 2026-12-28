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
    property bool fromList: false
    property var seenFrom: ({
            page: 0,
            y: 0
        })
    property var seenTo: ({
            page: 0,
            y: 0
        })
    readonly property var listKeys: ({
            [Qt.Key_J]: "down",
            [Qt.Key_Down]: "down",
            [Qt.Key_K]: "up",
            [Qt.Key_Up]: "up",
            [Qt.Key_H]: "previousPage",
            [Qt.Key_L]: "nextPage",
            [Qt.Key_E]: "edit",
            [Qt.Key_D]: "delete",
            [Qt.Key_R]: "recolour",
            [Qt.Key_Escape]: "leave"
        })
    readonly property bool ready: doc !== null && doc.ready
    readonly property var marks: {
        if (!ready)
            return [];
        const wanted = words.toLowerCase();
        return doc.marks.filter(mark => (onlyStyle === "" || mark.styleId === onlyStyle) && (wanted === "" || [mark.quoted, mark.note, mark.shortId, mark.meaning, mark.author].concat(mark.replies.map(reply => reply.text)).some(text => text.toLowerCase().includes(wanted))));
    }
    signal leave

    color: theme.background

    function edit(what) {
        if (!ready || doc.selectedMark === "")
            return;
        if (!doc.canMark) {
            win.say(doc.whyNoMarks);
            return;
        }
        keep();
        const mark = doc.mark(doc.selectedMark);
        editingMark = mark.id;
        draft = what === "note" ? mark.note : "";
        editing = what;
    }
    function editWhenReady() {
        keep();
        waiting = true;
    }
    function keep() {
        if (editing !== "" && ready && doc.mark(editingMark).id !== undefined) {
            if (editing === "note")
                doc.setNote(editingMark, draft);
            else
                doc.reply(editingMark, draft);
        }
        editing = "";
        editingMark = "";
    }
    function drop() {
        editing = "";
        editingMark = "";
        draft = "";
    }
    function finish() {
        keep();
        fromList ? focusList() : leave();
        fromList = false;
    }
    function focusList() {
        list.forceActiveFocus();
    }
    function jump(mark) {
        doc.clearSelection();
        doc.selectedMark = mark.id;
        doc.goTo(mark.page, mark.rects[0].y);
    }
    function after(mark, spot) {
        const last = mark.rects[mark.rects.length - 1];
        return mark.page > spot.page || mark.page === spot.page && last.y + last.height >= spot.y;
    }
    function listKey(what) {
        const row = marks.findIndex(mark => mark.id === doc.selectedMark);
        const page = row >= 0 ? marks[row].page : doc.page;
        let to = -1;
        if (what === "leave") {
            leave();
        } else if (what === "down") {
            to = row >= 0 ? row + 1 : marks.findIndex(mark => mark.page >= page);
        } else if (what === "up") {
            to = row >= 0 ? row - 1 : marks.findLastIndex(mark => mark.page <= page);
        } else if (what === "nextPage") {
            to = marks.findIndex(mark => mark.page > page);
        } else if (what === "previousPage") {
            const before = marks.findLast(mark => mark.page < page);
            to = before ? marks.findIndex(mark => mark.page === before.page) : -1;
        } else if (row < 0) {
            return;
        } else if (what === "edit") {
            fromList = true;
            edit("note");
        } else if (what === "delete" && doc.canMark && marks[row].removable) {
            const gone = marks[row].id;
            if (marks.length > 1)
                jump(marks[row + 1] || marks[row - 1]);
            doc.deleteMark(gone);
        } else if (what === "recolour" && doc.canMark) {
            const styles = doc.styles;
            doc.recolour(marks[row].id, styles[(styles.findIndex(style => style.id === marks[row].styleId) + 1) % styles.length].id);
        }
        if (to >= 0 && to < marks.length)
            jump(marks[to]);
    }
    function glide(row, mode) {
        slide.stop();
        const from = list.contentY;
        list.positionViewAtIndex(row, mode);
        const to = list.contentY;
        if (Math.abs(to - from) < 1)
            return;
        list.contentY = from;
        slide.row = row;
        slide.mode = mode;
        slide.from = from;
        slide.to = to;
        slide.start();
    }
    function follow() {
        const row = marks.findIndex(mark => ready && mark.id === doc.selectedMark);
        list.currentIndex = row;
        if (row >= 0)
            Qt.callLater(() => {
                if (row < list.count)
                    glide(row, ListView.Contain);
            });
    }
    function flow(from, to) {
        seenFrom = from;
        seenTo = to;
        if (editing !== "" || waiting || marks.length === 0)
            return;
        const chosen = marks.find(mark => mark.id === doc.selectedMark);
        if (chosen && after(chosen, from) && !after(chosen, to))
            return;
        const row = marks.findIndex(mark => after(mark, from));
        glide(row >= 0 ? row : marks.length - 1, ListView.Beginning);
    }

    onDocChanged: {
        drop();
        onlyStyle = "";
        words = "";
        waiting = false;
    }
    onMarksChanged: {
        slide.stop();
        follow();
        Qt.callLater(() => {
            if (ready)
                flow(seenFrom, seenTo);
        });
    }
    Connections {
        target: rail.doc
        function onSelectedMarkChanged() {
            if (rail.editing !== "" && rail.doc.selectedMark !== rail.editingMark)
                rail.keep();
            rail.follow();
        }
        function onMarksWritten() {
            if (rail.waiting && rail.doc.selectedMark !== "") {
                rail.waiting = false;
                rail.edit("note");
            }
        }
        function onFailed() {
            rail.waiting = false;
        }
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
                text: rail.ready ? qsTr("%Ln marks", "", rail.doc.marks.length) + " · " + qsTr("%Ln notes", "", rail.doc.marks.filter(mark => mark.note !== "" || mark.replies.length > 0).length) : ""
                font.pixelSize: Look.body
                font.bold: true
                elide: Text.ElideRight
            }
            IconBtn {
                glyph: "pen"
                tip: qsTr("What the colours mean here")
                onClicked: win.run("meanings")
            }
            IconBtn {
                glyph: "close"
                tip: qsTr("Hide the notes")
                onClicked: {
                    backend.settings.notesShown = false;
                    rail.leave();
                }
            }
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
                    background: Rectangle {
                        radius: Math.min(12, theme.radius + 4)
                        color: chip.on ? theme.raised : "transparent"
                        border.color: chip.on ? theme.accent : theme.line
                    }
                    contentItem: Item {
                        Row {
                            id: chipRow
                            anchors.centerIn: parent
                            spacing: 5
                            Rectangle {
                                width: 10
                                height: 10
                                radius: 5
                                color: chip.modelData.colour
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Label {
                                text: (chip.modelData.meaning || qsTr("Highlight")) + "  " + rail.doc.marks.filter(mark => mark.styleId === chip.modelData.id).length
                                font.pixelSize: Look.small
                            }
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
            Keys.onEscapePressed: {
                rail.words = "";
                rail.leave();
            }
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
            highlightFollowsCurrentItem: false
            model: rail.marks
            onMovementStarted: slide.stop()
            Keys.onShortcutOverride: event => event.accepted = event.modifiers === Qt.NoModifier && rail.listKeys[event.key] !== undefined
            Keys.onPressed: event => {
                const what = event.modifiers === Qt.NoModifier ? rail.listKeys[event.key] : undefined;
                if (what === undefined || !rail.ready)
                    return;
                event.accepted = true;
                rail.listKey(what);
            }
            NumberAnimation {
                id: slide
                property int row: 0
                property int mode: ListView.Contain
                target: list
                property: "contentY"
                duration: 180
                easing.type: Easing.OutCubic
                onFinished: if (row < list.count)
                    list.positionViewAtIndex(row, mode)
            }
            ScrollBar.vertical: ScrollBar {}

            delegate: Rectangle {
                id: card
                required property int index
                required property var modelData
                readonly property bool current: rail.ready && modelData.id === rail.doc.selectedMark
                readonly property var editor: slot.item
                readonly property bool editingHere: rail.editing !== "" && rail.editingMark === modelData.id
                objectName: "card" + index
                width: ListView.view.width - 10
                height: body.implicitHeight + 18
                radius: Math.min(8, theme.radius)
                color: current ? theme.raised : theme.sunken
                border.color: current ? theme.accent : theme.line
                onActiveFocusChanged: if (activeFocus && editor)
                    editor.box.forceActiveFocus()

                TapHandler {
                    onTapped: {
                        rail.jump(card.modelData);
                        if (!card.editingHere)
                            rail.focusList();
                    }
                    onDoubleTapped: {
                        rail.fromList = true;
                        rail.edit("note");
                    }
                }
                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: {
                        rail.jump(card.modelData);
                        choices.mark = card.modelData;
                        choices.popup();
                    }
                }

                Rectangle {
                    x: 1
                    y: 8
                    width: 4
                    height: parent.height - 16
                    radius: 2
                    color: card.modelData.colour
                }

                ColumnLayout {
                    id: body
                    anchors {
                        left: parent.left
                        right: parent.right
                        top: parent.top
                        leftMargin: 14
                        rightMargin: 10
                        topMargin: 9
                    }
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Label {
                            Layout.fillWidth: true
                            text: card.modelData.meaning !== "" ? card.modelData.meaning : card.modelData.type === "Highlight" ? qsTr("Highlight") : qsTr("Note")
                            font.pixelSize: Look.small
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        Label {
                            text: (card.index + 1) + "/" + rail.marks.length
                            font.pixelSize: Look.tiny
                            opacity: Look.faint
                        }
                        Label {
                            text: "#" + card.modelData.shortId
                            font.pixelSize: Look.tiny
                            font.family: "monospace"
                            opacity: Look.faint
                            TapHandler {
                                onTapped: backend.copy("#" + card.modelData.shortId)
                            }
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: card.modelData.quoted !== ""
                        text: card.modelData.quoted
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        maximumLineCount: card.current ? 40 : 4
                        elide: Text.ElideRight
                        font.pixelSize: Look.text
                        font.italic: true
                        opacity: Look.soft
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: card.modelData.note !== "" && !(card.editingHere && rail.editing === "note")
                        text: card.modelData.note
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        font.pixelSize: Look.body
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
                                Label {
                                    Layout.fillWidth: true
                                    text: (reply.modelData.author || qsTr("Reply")) + "  " + reply.modelData.when
                                    font.pixelSize: Look.tiny
                                    opacity: Look.faint
                                    elide: Text.ElideRight
                                }
                                IconBtn {
                                    glyph: "close"
                                    size: 10
                                    implicitWidth: 20
                                    implicitHeight: 20
                                    visible: card.current && rail.ready && rail.doc.canMark
                                    tip: qsTr("Delete this reply")
                                    onClicked: rail.doc.removeReply(card.modelData.id, reply.index)
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                text: reply.modelData.text
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                font.pixelSize: Look.text
                            }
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
                                Component.onCompleted: {
                                    text = rail.draft;
                                    cursorPosition = length;
                                    forceActiveFocus();
                                }
                                onVisibleChanged: if (visible)
                                    forceActiveFocus()
                                onTextChanged: rail.draft = text
                                Keys.onPressed: event => {
                                    if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) {
                                        event.accepted = true;
                                        rail.finish();
                                    } else if (event.key === Qt.Key_Escape) {
                                        event.accepted = true;
                                        rail.finish();
                                    }
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Label {
                                    Layout.fillWidth: true
                                    text: qsTr("Ctrl+Enter saves")
                                    font.pixelSize: Look.tiny
                                    opacity: Look.faint
                                    elide: Text.ElideRight
                                }
                                Btn {
                                    text: qsTr("Discard")
                                    onClicked: {
                                        rail.drop();
                                        rail.finish();
                                    }
                                }
                                Btn {
                                    primary: true
                                    text: qsTr("Save")
                                    onClicked: rail.finish()
                                }
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: card.current && !card.editingHere && rail.ready && rail.doc.canMark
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
                                contentItem: Item {
                                    Rectangle {
                                        anchors.centerIn: parent
                                        width: 14
                                        height: 14
                                        radius: 7
                                        color: dot.modelData.colour
                                        border.width: card.modelData.styleId === dot.modelData.id ? 2 : 0
                                        border.color: theme.foreground
                                    }
                                }
                                ToolTip.visible: hovered
                                ToolTip.delay: 250
                                ToolTip.text: modelData.meaning || qsTr("No meaning yet")
                            }
                        }
                        Item {
                            Layout.fillWidth: true
                        }
                        IconBtn {
                            glyph: "notes"
                            size: 15
                            implicitWidth: 28
                            tip: card.modelData.note !== "" ? qsTr("Edit the note") : qsTr("Write a note")
                            onClicked: rail.edit("note")
                        }
                        IconBtn {
                            glyph: "undo"
                            size: 15
                            implicitWidth: 28
                            tip: qsTr("Reply")
                            onClicked: rail.edit("reply")
                        }
                        IconBtn {
                            glyph: "spark"
                            size: 15
                            implicitWidth: 28
                            visible: backend.settings.aiEnabled
                            tip: qsTr("Ask AI")
                            onClicked: win.run("askAI")
                        }
                        IconBtn {
                            glyph: "trash"
                            size: 15
                            implicitWidth: 28
                            visible: card.modelData.removable
                            tip: qsTr("Delete this mark")
                            onClicked: rail.doc.deleteMark(card.modelData.id)
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        font.pixelSize: Look.tiny
                        opacity: Look.faint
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
                opacity: Look.muted
                font.pixelSize: Look.text
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: theme.line
            visible: foot.visible
        }
        ColumnLayout {
            id: foot
            Layout.fillWidth: true
            Layout.margins: 6
            Layout.leftMargin: 10
            spacing: 0
            visible: rail.ready && (rail.doc.marks.length > 0 || backend.notes.file !== "")
            RowLayout {
                Layout.fillWidth: true
                spacing: 2
                Btn {
                    objectName: "exportNotes"
                    leftPadding: 4
                    text: qsTr("Export")
                    onClicked: exportMenu.popup(this, 0, -exportMenu.implicitHeight)
                    Menu {
                        id: exportMenu
                        objectName: "exportMenu"
                        MenuItem {
                            text: qsTr("Export as Markdown")
                            onTriggered: backend.exportNotes()
                        }
                        MenuItem {
                            text: qsTr("Copy as Markdown")
                            onTriggered: backend.copyNotes()
                        }
                        MenuItem {
                            text: qsTr("Open the notes file")
                            enabled: backend.notes.file !== ""
                            onTriggered: backend.notes.openFile()
                        }
                        MenuItem {
                            text: qsTr("Show the notes file in the file manager")
                            enabled: backend.notes.file !== ""
                            onTriggered: backend.showInFiles(backend.notes.file)
                        }
                    }
                }
                Btn {
                    visible: backend.settings.aiEnabled
                    enabled: rail.ready && rail.doc.marks.length > 0
                    text: qsTr("Ask AI")
                    tip: qsTr("Ask AI about every note")
                    onClicked: win.run("askNotes")
                }
                Item {
                    Layout.fillWidth: true
                }
                IconBtn {
                    glyph: "trash"
                    enabled: rail.ready && rail.doc.canMark && rail.doc.marks.length > 0
                    tip: qsTr("Delete every mark")
                    onClicked: win.run("deleteAllMarks")
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                Layout.leftMargin: 4
                spacing: 7
                readonly property string how: backend.notes.state
                Glyph {
                    Layout.preferredWidth: 15
                    Layout.preferredHeight: 15
                    name: parent.how === "synced" ? "check" : parent.how === "saving" ? "clock" : "alert"
                    color: parent.how === "synced" ? theme.accent : theme.foreground
                    opacity: parent.how === "synced" ? 1 : 0.6
                }
                Label {
                    objectName: "notesState"
                    Layout.fillWidth: true
                    font.pixelSize: Look.small
                    opacity: Look.soft
                    elide: Text.ElideRight
                    text: ({
                            "synced": qsTr("Notes file up to date"),
                            "stale": qsTr("Notes file out of date"),
                            "saving": qsTr("Writing the notes file"),
                            "off": qsTr("Notes file turned off"),
                            "foreign": qsTr("A file with that name is not ours"),
                            "none": qsTr("No notes file yet")
                        })[parent.how] || ""
                }
                Btn {
                    objectName: "syncNotes"
                    visible: parent.how === "stale" || parent.how === "off"
                    implicitHeight: 28
                    text: parent.how === "off" ? qsTr("Turn on") : qsTr("Sync")
                    tip: qsTr("Write the marks and notes to a Markdown file beside the PDF")
                    onClicked: backend.notes.sync()
                }
            }
        }
    }
    Menu {
        id: choices
        property var mark: ({})
        MenuItem {
            text: qsTr("Copy the note")
            enabled: (choices.mark.note || "") !== ""
            onTriggered: backend.copy(choices.mark.note)
        }
        MenuItem {
            text: qsTr("Copy the passage")
            enabled: (choices.mark.quoted || "") !== ""
            onTriggered: backend.copy(choices.mark.quoted)
        }
        MenuItem {
            text: qsTr("Copy the mark's id")
            onTriggered: backend.copy("#" + choices.mark.shortId)
        }
        MenuItem {
            text: choices.mark.note ? qsTr("Edit the note") : qsTr("Write a note")
            enabled: rail.ready && rail.doc.canMark
            onTriggered: rail.edit("note")
        }
        MenuItem {
            text: qsTr("Reply")
            enabled: rail.ready && rail.doc.canMark
            onTriggered: rail.edit("reply")
        }
        MenuItem {
            text: qsTr("Ask AI")
            enabled: backend.settings.aiEnabled
            onTriggered: win.run("askAI")
        }
        MenuItem {
            text: qsTr("Delete this mark")
            enabled: rail.ready && rail.doc.canMark && choices.mark.removable === true
            onTriggered: rail.doc.deleteMark(choices.mark.id)
        }
    }
    Rectangle {
        anchors.left: parent.left
        width: 1
        height: parent.height
        color: theme.line
    }
}
