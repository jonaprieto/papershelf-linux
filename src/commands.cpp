#include "commands.h"

#include <QKeyCombination>
#include <QKeySequence>

QList<Commands::Command> Commands::table() {
    const QString around = tr("Getting around");
    const QString views = tr("Views");
    const QString reading = tr("Reading");
    const QString marking = tr("Marks and notes");
    const QString library = tr("Library");
    return {
        {"palette", around, "anywhere", tr("Open the command palette"), {"Ctrl+K"}, "search find command go"},
        {"focusSearch", around, "anywhere", tr("Search the library"), {"/"}, "find filter"},
        {"showLibrary", around, "anywhere", tr("Show the library"), {"Ctrl+0"}, "home shelf papers"},
        {"nextTab", around, "anywhere", tr("Next tab"), {"Ctrl+Tab", "Ctrl+PgDown"}, ""},
        {"previousTab", around, "anywhere", tr("Previous tab"), {"Ctrl+Shift+Tab", "Ctrl+PgUp"}, ""},
        {"back", around, "reader", tr("Go back to the previous place"), {"Alt+Left", "Ctrl+["}, "history"},
        {"forward", around, "reader", tr("Go forward to the next place"), {"Alt+Right", "Ctrl+]"}, "history"},
        {"moveDown", around, "anywhere", tr("Move down the page or the list"), {"J"}, "scroll vim"},
        {"moveUp", around, "anywhere", tr("Move up the page or the list"), {"K"}, "scroll vim"},
        {"moveLeft", around, "anywhere", tr("Move left"), {"H"}, "scroll vim"},
        {"moveRight", around, "anywhere", tr("Move right"), {"L"}, "scroll vim"},
        {"shortcuts", around, "anywhere", tr("Every shortcut"), {"?", "F1"}, "keyboard keys help"},
        {"openSettings", around, "anywhere", tr("Open the settings"), {"Ctrl+,"}, "preferences options configure"},
        {"quit", around, "anywhere", tr("Quit"), {"Q", "Ctrl+Q"}, "exit close"},

        {"viewCovers", views, "library", tr("Show covers"), {"Ctrl+1"}, "grid shelf"},
        {"viewList", views, "library", tr("Show a list"), {"Ctrl+2"}, "table rows"},
        {"toggleSidebar", views, "anywhere", tr("Show or hide the sidebar"), {"Ctrl+B"}, "panel left"},
        {"toggleContents", views, "reader", tr("Show or hide the contents"), {"Ctrl+Shift+T"}, "outline thumbnails panel"},
        {"toggleNotes", views, "reader", tr("Show or hide the notes"), {"Ctrl+Shift+N"}, "marks panel right"},
        {"presentation", views, "reader", tr("Presentation"), {"F5", "Ctrl+Shift+F"}, "full screen slides zen"},
        {"fullScreen", views, "anywhere", tr("Full screen"), {"F11"}, ""},
        {"pageColourNormal", views, "reader", tr("Page colour: normal"), {}, "background paper white"},
        {"pageColourSepia", views, "reader", tr("Page colour: sepia"), {}, "background paper warm"},
        {"pageColourTint", views, "reader", tr("Page colour: dark tint"), {}, "background paper dark"},
        {"pageColourNight", views, "reader", tr("Page colour: white on black"), {}, "background paper invert dark night"},

        {"findInDocument", reading, "reader", tr("Find in this paper"), {"Ctrl+F"}, "search"},
        {"findNext", reading, "reader", tr("Next match"), {"F3", "Ctrl+G"}, "search"},
        {"findPrevious", reading, "reader", tr("Previous match"), {"Shift+F3", "Ctrl+Shift+G"}, "search"},
        {"goToPage", reading, "reader", tr("Go to a page"), {"G"}, "jump number"},
        {"nextPage", reading, "reader", tr("Next page"), {}, ""},
        {"previousPage", reading, "reader", tr("Previous page"), {}, ""},
        {"firstPage", reading, "reader", tr("First page"), {"Home"}, "start beginning"},
        {"lastPage", reading, "reader", tr("Last page"), {"End"}, ""},
        {"zoomIn", reading, "reader", tr("Zoom in"), {"Ctrl+=", "Ctrl++"}, "bigger larger"},
        {"zoomOut", reading, "reader", tr("Zoom out"), {"Ctrl+-"}, "smaller"},
        {"fitWidth", reading, "reader", tr("Fit the width"), {"W"}, "zoom"},
        {"fitPage", reading, "reader", tr("Fit the page"), {"P"}, "zoom whole"},
        {"actualSize", reading, "reader", tr("Actual size"), {}, "zoom 100%"},
        {"toggleBookmark", reading, "reader", tr("Add or remove a bookmark here"), {"Ctrl+D"}, "favourite"},
        {"showBookmarks", reading, "reader", tr("Show the bookmarks"), {}, ""},
        {"showOutline", reading, "reader", tr("Show the outline"), {}, "contents table"},
        {"showThumbnails", reading, "reader", tr("Show the page thumbnails"), {}, "contents pages"},
        {"toggleSplit", reading, "reader", tr("Split or join the reader"), {"Ctrl+\\"}, "side by side two panes beside"},
        {"otherPane", reading, "reader", tr("Move to the other pane"), {"F6"}, "split focus switch side"},
        {"closeTab", reading, "reader", tr("Close this tab"), {"Ctrl+W"}, ""},
        {"closeAllTabs", reading, "anywhere", tr("Close every tab"), {}, ""},

        {"highlight1", marking, "reader", tr("Mark with highlighter %1").arg(1), {"1"}, "highlight colour"},
        {"highlight2", marking, "reader", tr("Mark with highlighter %1").arg(2), {"2"}, "highlight colour"},
        {"highlight3", marking, "reader", tr("Mark with highlighter %1").arg(3), {"3"}, "highlight colour"},
        {"highlight4", marking, "reader", tr("Mark with highlighter %1").arg(4), {"4"}, "highlight colour"},
        {"highlight5", marking, "reader", tr("Mark with highlighter %1").arg(5), {"5"}, "highlight colour"},
        {"highlight6", marking, "reader", tr("Mark with highlighter %1").arg(6), {"6"}, "highlight colour"},
        {"highlight7", marking, "reader", tr("Mark with highlighter %1").arg(7), {"7"}, "highlight colour"},
        {"highlight8", marking, "reader", tr("Mark with highlighter %1").arg(8), {"8"}, "highlight colour"},
        {"highlight9", marking, "reader", tr("Mark with highlighter %1").arg(9), {"9"}, "highlight colour"},
        {"armHighlighter", marking, "reader", tr("Mark every selection as it is made"), {"M"}, "highlighter pen mode"},
        {"addNote", marking, "reader", tr("Write a note on the selection or the mark"), {"N"}, "comment annotate"},
        {"reply", marking, "reader", tr("Reply to the mark's note"), {"Shift+R"}, "comment answer"},
        {"askAI", marking, "reader", tr("Ask AI about the selection or the mark"), {"A"}, "claude codex explain question"},
        {"askNotes", marking, "reader", tr("Ask AI about every note in this paper"), {}, "claude codex question"},
        {"askPaper", marking, "reader", tr("Ask AI about this paper"), {"Shift+A"}, "claude codex question summary"},
        {"meanings", marking, "reader", tr("Change what the colours mean here"), {}, "highlighter meaning folder paper"},
        {"deleteAllMarks", marking, "reader", tr("Delete every mark in this paper"), {}, "remove highlights clear"},
        {"focusNotes", marking, "reader", tr("Move the keys to the notes"), {"Shift+L"}, "list panel focus"},
        {"focusPages", marking, "reader", tr("Move the keys to the page"), {"Shift+H"}, "focus"},
        {"syncNotes", marking, "reader", tr("Write this paper's notes file now"), {}, "sync markdown sidecar"},
        {"nextMark", marking, "reader", tr("Next mark"), {"Alt+Down"}, "highlight"},
        {"previousMark", marking, "reader", tr("Previous mark"), {"Alt+Up"}, "highlight"},
        {"deleteMark", marking, "reader", tr("Delete the selected mark"), {"Delete", "Backspace"}, "remove highlight"},
        {"copyText", marking, "reader", tr("Copy the selection or the mark's text"), {"Ctrl+C"}, "clipboard"},
        {"undo", marking, "reader", tr("Undo"), {"Ctrl+Z"}, ""},
        {"redo", marking, "reader", tr("Redo"), {"Ctrl+Shift+Z", "Ctrl+Y"}, ""},
        {"copyNotes", marking, "reader", tr("Copy this paper's notes as Markdown"), {}, "export"},
        {"exportNotes", marking, "reader", tr("Export this paper's notes as Markdown"), {}, "save"},
        {"openNotesFile", marking, "reader", tr("Open this paper's notes file"), {}, "markdown sidecar"},

        {"openFile", library, "anywhere", tr("Open a PDF"), {"Ctrl+O"}, "file document"},
        {"addSource", library, "anywhere", tr("Add a folder to the library"), {"Ctrl+Shift+O"}, "source"},
        {"refresh", library, "anywhere", tr("Read the folders again"), {"Ctrl+R"}, "rescan reload scan"},
        {"openSelected", library, "library", tr("Open the selected paper"), {"Return", "Enter"}, ""},
        {"openBeside",
         library,
         "library",
         tr("Open the selected paper beside the last one"),
         {"Shift+Return", "Shift+Enter"},
         "split side by side pane"},
        {"clearFilters", library, "library", tr("Clear the search and the filters"), {}, "reset"},
        {"editDetails", library, "anywhere", tr("Edit the title, author and year"), {"E"}, "metadata identify ai"},
        {"editTags", library, "anywhere", tr("Tag this paper"), {"T"}, "label keyword category"},
        {"copyCitation", library, "anywhere", tr("Copy this paper's citation"), {"B"}, "bibtex cite reference"},
        {"showCitation", library, "anywhere", tr("Show this paper's citation"), {"Shift+B"}, "bibtex cite edit doi look up"},
        {"viewBibliography",
         library,
         "anywhere",
         tr("Show the bibliography of the papers listed"),
         {"Ctrl+Shift+B"},
         "bibtex citations references"},
        {"copyBibliography", library, "anywhere", tr("Copy the bibliography"), {}, "bibtex citations export"},
        {"saveBibliography", library, "anywhere", tr("Save the bibliography"), {}, "bibtex bib export file"},
        {"rename", library, "anywhere", tr("Rename this paper's file"), {"F2"}, "name file"},
        {"renameListed", library, "anywhere", tr("Rename the papers listed by a pattern"), {"Ctrl+F2"}, "names files batch tidy"},
        {"undoRename", library, "library", tr("Undo the last renaming"), {"Ctrl+Z"}, "names back restore"},
        {"duplicates", library, "library", tr("Find duplicates"), {"Ctrl+D"}, "copies same twins clean"},
        {"trash", library, "library", tr("Move the paper to the trash"), {"Delete"}, "remove delete file"},
        {"showInFiles", library, "anywhere", tr("Show in the file manager"), {"Ctrl+Shift+R"}, "folder reveal location"},
        {"copyPath", library, "anywhere", tr("Copy the paper's path"), {}, "file location"},
        {"copyName", library, "anywhere", tr("Copy the paper's file name"), {}, ""},
    };
}

Commands::Commands(Settings &settings, QObject *parent) : QObject(parent), m_settings(settings) {
    connect(&settings, &Settings::valueChanged, this, [this](const QString &key) {
        if (key == "shortcuts")
            emit changed();
    });
}

QStringList Commands::current(const Command &command) const {
    const QVariantMap chosen = m_settings.value("shortcuts").toMap();
    if (!chosen.contains(command.id))
        return command.keys;
    const QString sequence = chosen[command.id].toString();
    return sequence.isEmpty() ? QStringList() : QStringList{sequence};
}

QVariantList Commands::list() const {
    const QVariantMap chosen = m_settings.value("shortcuts").toMap();
    QVariantList out;
    for (const Command &command : table()) {
        const QStringList keys = current(command);
        out.append(QVariantMap{{"id", command.id},
                               {"group", command.group},
                               {"scope", command.scope},
                               {"title", command.title},
                               {"keys", keys.join("  ")},
                               {"key", keys.value(0)},
                               {"aliases", command.aliases},
                               {"changed", chosen.contains(command.id)}});
    }
    return out;
}

QVariantList Commands::bindings() const {
    QVariantList out;
    for (const Command &command : table()) {
        for (const QString &key : current(command)) {
            const QKeySequence sequence(key);
            const Qt::KeyboardModifiers modifiers = sequence.isEmpty() ? Qt::NoModifier : sequence[0].keyboardModifiers();
            const bool plain = !(modifiers & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) &&
                               (sequence.isEmpty() || sequence[0].key() < Qt::Key_F1 || sequence[0].key() > Qt::Key_F35);
            out.append(QVariantMap{{"id", command.id}, {"scope", command.scope}, {"sequence", key}, {"plain", plain}});
        }
    }
    return out;
}

QString Commands::keysOf(const QString &id) const {
    for (const Command &command : table())
        if (command.id == id)
            return current(command).value(0);
    return {};
}

QString Commands::titleOf(const QString &id) const {
    for (const Command &command : table())
        if (command.id == id)
            return command.title;
    return {};
}

QString Commands::sequenceFor(int key, int modifiers) const {
    static const QList<int> alone{0,
                                  Qt::Key_unknown,
                                  Qt::Key_Shift,
                                  Qt::Key_Control,
                                  Qt::Key_Alt,
                                  Qt::Key_Meta,
                                  Qt::Key_AltGr,
                                  Qt::Key_Super_L,
                                  Qt::Key_Super_R,
                                  Qt::Key_CapsLock};
    if (alone.contains(key))
        return {};
    Qt::KeyboardModifiers held(modifiers & ~int(Qt::KeypadModifier));
    const bool letter = key >= Qt::Key_A && key <= Qt::Key_Z;
    if (key > Qt::Key_Space && key < 0x100 && !letter && !(held & ~Qt::ShiftModifier))
        held &= ~Qt::ShiftModifier;
    return QKeySequence(QKeyCombination(held, Qt::Key(key))).toString(QKeySequence::PortableText);
}

QString Commands::holderOf(const QString &sequence, const QString &exceptId) const {
    const QKeySequence wanted(sequence);
    const QList<Command> commands = table();
    QString scope;
    for (const Command &command : commands)
        if (command.id == exceptId)
            scope = command.scope;
    for (const Command &command : commands) {
        if (command.id == exceptId || (scope != "anywhere" && command.scope != "anywhere" && command.scope != scope))
            continue;
        for (const QString &key : current(command))
            if (QKeySequence(key) == wanted)
                return command.id;
    }
    return {};
}

void Commands::release(const QString &sequence, const QString &id, QVariantMap &chosen) {
    for (QString holder = holderOf(sequence, id); !holder.isEmpty(); holder = holderOf(sequence, id)) {
        QString left;
        for (const Command &command : table())
            if (command.id == holder)
                for (const QString &key : current(command))
                    if (left.isEmpty() && QKeySequence(key) != QKeySequence(sequence))
                        left = key;
        chosen[holder] = left;
        m_settings.set("shortcuts", chosen);
    }
}

void Commands::rebind(const QString &id, const QString &sequence) {
    QVariantMap chosen = m_settings.value("shortcuts").toMap();
    if (!sequence.isEmpty())
        release(sequence, id, chosen);
    chosen[id] = sequence;
    m_settings.set("shortcuts", chosen);
}

void Commands::restore(const QString &id) {
    QVariantMap chosen = m_settings.value("shortcuts").toMap();
    for (const Command &command : table())
        if (command.id == id)
            for (const QString &key : command.keys)
                release(key, id, chosen);
    chosen.remove(id);
    m_settings.set("shortcuts", chosen);
}

void Commands::restoreAll() { m_settings.restore("shortcuts"); }
