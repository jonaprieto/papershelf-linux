import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Panel {
    id: panel
    property string path: ""
    property var stored: ({
            text: "",
            made: "",
            kept: false,
            origin: "",
            updated: ""
        })
    property var drafts: ({})
    property string source: ""
    property var changed: []
    readonly property var citations: backend.citations
    readonly property var verdict: backend.settings.bibStandard && citations.judge(box.text)
    readonly property bool dirty: box.text.trim() !== stored.text.trim()

    function edit(where) {
        path = where;
        stored = citations.of(where);
        const draft = drafts[where];
        source = draft ? draft.source : "";
        changed = [];
        box.text = draft ? draft.text : stored.text;
        open();
        backend.assistant.identifier.refresh();
        box.forceActiveFocus();
        box.cursorPosition = 0;
    }
    function keep() {
        if (!citations.keep(path, box.text, source !== "" ? source : "you"))
            return;
        delete drafts[path];
        stored = citations.of(path);
        source = "";
        changed = [];
    }
    function origin() {
        if (!stored.kept)
            return qsTr("Made from the title, author and year in the library.");
        return stored.origin === "you" ? qsTr("Kept by you, %1.").arg(stored.updated) : stored.origin === "the model" ? qsTr("Kept from AI, %1.").arg(stored.updated) : qsTr("Kept from %1, %2.").arg(stored.origin).arg(stored.updated);
    }

    modal: false
    closePolicy: Popup.CloseOnEscape
    x: rightToLeft ? 0 : parent.width - width
    y: 40
    width: Math.min(520, parent.width)
    height: parent.height - 40
    onAboutToHide: {
        if (dirty)
            drafts[path] = {
                text: box.text,
                source: source
            };
        else
            delete drafts[path];
        if (citations.working && !citations.batch)
            citations.stop();
    }

    Connections {
        target: panel.citations
        function onSuggested(path, text, origin, changed) {
            if (path !== panel.path || !panel.opened)
                return;
            box.text = text;
            panel.source = origin;
            panel.changed = changed;
        }
    }

    contentItem: ColumnLayout {
        spacing: 10
        LayoutMirroring.enabled: panel.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: qsTr("Citation")
                font.pixelSize: 17
                font.bold: true
            }
            IconBtn {
                glyph: "gear"
                tip: qsTr("Citation settings")
                onClicked: {
                    panel.close();
                    win.openSettings("citations");
                }
            }
            IconBtn {
                glyph: "close"
                tip: qsTr("Close")
                onClicked: panel.close()
            }
        }
        Label {
            Layout.fillWidth: true
            text: backend.shelf.details(panel.path).title || backend.shortPath(panel.path)
            font.pixelSize: 12
            opacity: 0.6
            elide: Text.ElideRight
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            LayoutMirroring.enabled: false
            LayoutMirroring.childrenInherit: true
            Area {
                id: box
                objectName: "citationBox"
                readonly property var shades: theme.colors
                font.family: "monospace"
                font.pixelSize: 12
                textFormat: TextEdit.PlainText
                hint: qsTr("BibTeX entry")
                Component.onCompleted: win.colourBibtex(textDocument)
                onShadesChanged: win.colourBibtex(textDocument)
                Keys.onPressed: event => {
                    if (event.modifiers === Qt.ControlModifier && (event.key === Qt.Key_S || event.key === Qt.Key_Return)) {
                        event.accepted = true;
                        panel.keep();
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Glyph {
                Layout.preferredWidth: 15
                Layout.preferredHeight: 15
                name: verdictText.good ? "check" : "alert"
                color: verdictText.good ? theme.colors.green || theme.foreground : theme.colors.orange || theme.accent
            }
            Label {
                id: verdictText
                objectName: "verdict"
                readonly property bool good: panel.verdict.parsed && panel.verdict.missing.length === 0
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: 12
                text: !panel.verdict.parsed ? qsTr("This does not read as a BibTeX entry.") : good ? qsTr("Complete for %1.").arg(standardName.text) : qsTr("Missing for %1: %2").arg(standardName.text).arg(panel.verdict.missing.join(", "))
            }
            Label {
                id: standardName
                visible: false
                text: backend.settings.bibStandard === "classic" ? "BibTeX" : "biblatex"
            }
        }
        Label {
            Layout.fillWidth: true
            visible: text !== ""
            wrapMode: Text.Wrap
            font.pixelSize: 12
            opacity: 0.75
            text: panel.source === "" || !panel.dirty ? "" : panel.changed.length > 0 ? qsTr("From %1, not kept yet. Changed: %2.").arg(panel.source === "the model" ? backend.assistant.identifier.name : panel.source).arg(panel.changed.join(", ")) : qsTr("From %1, not kept yet.").arg(panel.source === "the model" ? backend.assistant.identifier.name : panel.source)
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            opacity: 0.55
            text: panel.origin()
        }
        Flow {
            Layout.fillWidth: true
            spacing: 4
            Btn {
                objectName: "lookUp"
                enabled: !panel.citations.working
                text: qsTr("Look up")
                tip: qsTr("Asks doi.org, arXiv, Open Library or Crossref, with the DOI or number printed in the paper, else with its title")
                onClicked: panel.citations.lookUp(panel.path, box.text)
            }
            Btn {
                visible: backend.settings.aiEnabled
                enabled: !panel.citations.working
                text: qsTr("Ask %1").arg(backend.assistant.identifier.name)
                tip: qsTr("Sends the entry and the text of the first pages, and suggests a better entry")
                onClicked: panel.citations.improve(panel.path, box.text)
            }
            Btn {
                text: qsTr("Tidy")
                enabled: panel.verdict.parsed
                tip: qsTr("Writes it again the way the settings say")
                onClicked: box.text = panel.citations.tidy(box.text)
            }
            Btn {
                text: panel.stored.kept ? qsTr("Forget") : qsTr("Reset")
                enabled: panel.dirty || panel.stored.kept
                tip: qsTr("Goes back to the entry made from the library")
                onClicked: {
                    if (panel.stored.kept)
                        panel.citations.forget(panel.path);
                    panel.stored = panel.citations.of(panel.path);
                    panel.source = "";
                    panel.changed = [];
                    box.text = panel.stored.text;
                }
            }
            BusyIndicator {
                visible: panel.citations.working && !panel.citations.batch
                running: visible
                implicitWidth: 28
                implicitHeight: 28
                padding: 0
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Btn {
                objectName: "copyCitation"
                text: qsTr("Copy")
                onClicked: backend.copy(box.text, qsTr("Copied the citation"))
            }
            Item {
                Layout.fillWidth: true
            }
            Btn {
                objectName: "keepCitation"
                primary: true
                enabled: panel.dirty && panel.verdict.parsed
                text: qsTr("Keep")
                tip: qsTr("Keeps this entry for the paper. It is used everywhere from then on.")
                onClicked: panel.keep()
            }
        }
    }
}
