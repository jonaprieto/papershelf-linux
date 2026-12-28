import QtQuick

TextEdit {
    id: text
    readonly property var shades: theme.colors

    readOnly: true
    selectByMouse: true
    font.family: "monospace"
    font.pixelSize: Look.text
    textFormat: TextEdit.PlainText
    wrapMode: TextEdit.Wrap
    color: theme.foreground
    selectionColor: theme.accent
    selectedTextColor: theme.accentForeground
    Component.onCompleted: win.colourBibtex(textDocument)
    onShadesChanged: win.colourBibtex(textDocument)
}
