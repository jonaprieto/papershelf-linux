import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Panel {
    id: panel
    property var rows: []
    property var passages: []
    property string asked: ""

    function show(text) {
        open();
        field.text = text;
        list.currentIndex = 0;
        asked = "";
        refresh();
        field.forceActiveFocus();
        field.cursorPosition = text.length;
    }
    function look() {
        const text = field.text.trim();
        const plain = text.length > 1 && !/^[:\/>#]/.test(text);
        if (asked === text)
            return;
        asked = plain ? text : "";
        passages = [];
        if (plain)
            backend.findPassages(text);
    }
    function refresh() {
        look();
        const text = field.text.trim();
        const inReader = backend.tabs.current !== null;
        const out = [];
        if (text.startsWith(":")) {
            const page = inReader ? backend.tabs.current.pageForLabel(text.substring(1)) : -1;
            if (page >= 0)
                out.push({
                    kind: "page",
                    page: page,
                    text: qsTr("Go to page %1").arg(text.substring(1).trim()),
                    detail: ""
                });
        } else if (text.startsWith("/") && inReader) {
            if (text.length > 1)
                out.push({
                    kind: "find",
                    words: text.substring(1).trim(),
                    text: qsTr("Find “%1” in this paper").arg(text.substring(1).trim()),
                    detail: ""
                });
        } else if (text.startsWith("#")) {
            const wanted = text.substring(1).trim().toLowerCase();
            for (const tag of backend.shelf.tags)
                if (tag.name.toLowerCase().includes(wanted))
                    out.push({
                        kind: "tag",
                        name: tag.name,
                        text: tag.name,
                        detail: qsTr("%Ln papers", "", tag.count)
                    });
        } else {
            const words = (text.startsWith(">") ? text.substring(1) : text).trim().toLowerCase().split(/\s+/).filter(word => word !== "");
            if (!text.startsWith(">"))
                for (const paper of backend.shelf.find(text, 12))
                    out.push({
                        kind: "paper",
                        path: paper.path,
                        text: paper.title,
                        detail: paper.author !== "" ? paper.author : backend.shortPath(paper.folder)
                    });
            for (const hit of passages)
                out.push({
                    kind: "passage",
                    path: hit.path,
                    page: hit.page - 1,
                    words: hit.words,
                    text: win.markedSnippet(hit.snippet),
                    detail: (hit.page > 0 ? qsTr("p. %1").arg(hit.page) + " · " : "") + hit.title
                });
            for (const command of backend.commands.list) {
                if (command.id === "palette" || command.scope === "reader" && !inReader || command.scope === "library" && inReader)
                    continue;
                const about = (command.title + " " + command.aliases + " " + command.group).toLowerCase();
                if (words.every(word => about.includes(word)))
                    out.push({
                        kind: "command",
                        id: command.id,
                        text: command.title,
                        detail: command.key
                    });
            }
        }
        const kept = Math.max(0, list.currentIndex);
        rows = out;
        list.currentIndex = Math.min(kept, out.length - 1);
    }
    function choose(row) {
        const entry = rows[row];
        if (!entry)
            return;
        close();
        if (entry.kind === "paper")
            backend.tabs.open(entry.path);
        else if (entry.kind === "passage")
            backend.tabs.open(entry.path, entry.page, entry.words);
        else if (entry.kind === "tag")
            win.showTag(entry.name);
        else if (entry.kind === "page")
            win.reader.goToPage(entry.page, true);
        else if (entry.kind === "find") {
            win.rails.contentsRail.find();
            backend.tabs.current.find(entry.words);
        } else
            Qt.callLater(() => win.run(entry.id));
    }

    Connections {
        target: backend
        enabled: panel.visible
        function onPassagesFound(query, found) {
            if (query !== panel.asked)
                return;
            panel.passages = found;
            panel.refresh();
        }
    }

    x: Math.round((parent.width - width) / 2)
    y: Math.round(parent.height * 0.12)
    width: Math.min(620, parent.width - 40)
    padding: 10

    contentItem: ColumnLayout {
        spacing: 8
        LayoutMirroring.enabled: panel.rightToLeft
        LayoutMirroring.childrenInherit: true

        Field {
            id: field
            objectName: "paletteField"
            Layout.fillWidth: true
            implicitHeight: 40
            font.pixelSize: 15
            hint: backend.tabs.current !== null ? qsTr("Papers and commands.  : page   / find   # tags   > commands only") : qsTr("Papers and commands.  # tags   > commands only")
            onTextEdited: {
                list.currentIndex = 0;
                panel.refresh();
            }
            Keys.onDownPressed: list.incrementCurrentIndex()
            Keys.onUpPressed: list.decrementCurrentIndex()
            onAccepted: panel.choose(list.currentIndex)
        }
        ListView {
            id: list
            objectName: "paletteList"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, panel.parent.height * 0.6)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            highlightMoveDuration: 0
            model: panel.rows
            ScrollBar.vertical: ScrollBar {}
            delegate: AbstractButton {
                id: row
                required property int index
                required property var modelData
                width: ListView.view.width
                height: 34
                focusPolicy: Qt.NoFocus
                onClicked: panel.choose(index)
                background: Rectangle {
                    radius: Math.min(4, theme.radius)
                    color: row.ListView.isCurrentItem ? theme.accent : theme.foreground
                    opacity: row.ListView.isCurrentItem ? 0.18 : row.hovered ? 0.06 : 0
                }
                contentItem: RowLayout {
                    spacing: 8
                    Glyph {
                        Layout.leftMargin: 6
                        Layout.preferredWidth: 15
                        Layout.preferredHeight: 15
                        opacity: 0.6
                        name: row.modelData.kind === "paper" ? "book" : row.modelData.kind === "command" ? "chevron" : "search"
                    }
                    Label {
                        Layout.fillWidth: true
                        text: row.modelData.text
                        textFormat: row.modelData.kind === "passage" ? Text.StyledText : Text.PlainText
                        elide: Text.ElideRight
                        font.pixelSize: 13
                    }
                    Label {
                        Layout.rightMargin: 8
                        Layout.maximumWidth: row.width * 0.4
                        text: row.modelData.detail
                        elide: Text.ElideRight
                        font.pixelSize: 11
                        opacity: 0.55
                    }
                }
            }
        }
        Label {
            Layout.fillWidth: true
            Layout.margins: 8
            visible: panel.rows.length === 0
            text: qsTr("Nothing matches")
            opacity: 0.6
            font.pixelSize: 13
        }
    }
}
