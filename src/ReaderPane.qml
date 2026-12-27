import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Window

Item {
    id: pane
    property var doc: null
    property bool presenting: false
    property var shown: null
    property string mode: backend.settings.pageFit
    property real ratio: 1
    property real drawn: 1
    property string armed: ""
    readonly property real gap: presenting ? 0 : backend.settings.pageGap
    readonly property bool ready: doc !== null && doc.ready
    readonly property bool contents: backend.settings.contentsShown && !presenting
    readonly property bool notes: backend.settings.notesShown && !presenting
    readonly property alias notesRail: notesPane
    readonly property alias contentsRail: contentsPane
    readonly property var armedStyle: ready ? doc.styles.find(style => style.id === armed) : undefined
    property var placed: null
    property real keptY: 0

    function rectsOf(marks) { return marks.reduce((all, mark) => all.concat(mark.rects.map(rect => ({ rect: rect, colour: mark.colour }))), []) }
    function focusPages() { flick.forceActiveFocus() }

    function fitted(kind) {
        if (!ready)
            return 1
        const width = Math.max(80, flick.width - (presenting ? 0 : 32))
        if (kind === "actual")
            return 96 / 72
        const across = width / (presenting ? doc.pageSize(doc.page).width : doc.widest)
        if (kind === "width" && !presenting)
            return across
        return Math.min(across, Math.max(80, flick.height - 2 * gap) / doc.pageSize(doc.page).height)
    }
    function place(y, paper) {
        const page = (paper || doc).pageAt(y, ratio, gap)
        return { page: page, y: (y - (paper || doc).pageTop(page, ratio, gap)) / ratio }
    }
    function moveTo(page, y, above) {
        const top = doc.pageTop(page, ratio, gap) + y * ratio - above
        flick.contentY = Math.max(0, Math.min(top, Math.max(0, flick.contentHeight - flick.height)))
    }
    function rescale(next, above) {
        if (!ready || flick.height <= 0)
            return
        next = Math.max(0.1, Math.min(8, next))
        const spot = place(flick.contentY + above)
        const across = flick.contentWidth > flick.width ? (flick.contentX + flick.width / 2) / flick.contentWidth : 0.5
        ratio = next
        moveTo(spot.page, spot.y, above)
        flick.contentX = Math.max(0, flick.contentWidth * across - flick.width / 2)
        settle.restart()
        if (bar.visible)
            bar.settle()
    }
    function fit(kind) { mode = kind; rescale(fitted(kind), 0) }
    function zoom(factor, above) { mode = "custom"; rescale(ratio * factor, above === undefined ? flick.height / 2 : above) }
    function refit() { if (mode !== "custom") rescale(fitted(mode), 0) }

    function goToPage(page, remember) {
        if (!ready)
            return
        page = Math.max(0, Math.min(doc.pageCount - 1, page))
        if (remember)
            leave()
        if (presenting) {
            doc.page = page
            refit()
        }
        moveTo(page, 0, gap)
        doc.page = page
    }
    function show(page, y) {
        if (presenting) { goToPage(page, false); return }
        moveTo(page, Math.max(0, y), y > 0 ? flick.height * 0.3 : gap)
        doc.page = page
    }
    function leave() { const spot = place(flick.contentY); doc.leave(spot.page, spot.y) }
    function step(direction) { const spot = place(flick.contentY); doc.step(direction, spot.page, spot.y) }
    function turn(pages) { goToPage(doc.page + pages, false) }
    function scrollBy(amount) { flick.contentY = Math.max(0, Math.min(flick.contentY + amount, Math.max(0, flick.contentHeight - flick.height))) }

    function nudge(across, down) {
        if (presenting)
            turn(across + down)
        else if (down !== 0)
            scrollBy(down * 64)
        else
            flick.contentX = Math.max(0, Math.min(flick.contentX + across * 64, flick.contentWidth - flick.width))
    }

    function mark(index) {
        const style = ready ? doc.styles[index] : undefined
        if (!style)
            return
        if (doc.hasSelection)
            doc.highlight(style.id)
        else if (doc.selectedMark !== "")
            doc.recolour(doc.selectedMark, style.id)
        else if (armed !== "")
            armed = style.id
        else
            win.say(qsTr("Select some text or a mark first."))
    }
    function lastStyle() {
        const styles = doc.styles
        return (styles.find(style => style.id === backend.settings.lastHighlighter) || styles[0]).id
    }
    function writeNote() {
        if (!ready)
            return
        if (doc.hasSelection) {
            if (!doc.canMark) { win.say(doc.whyNoMarks); return }
            notesPane.editWhenReady()
            doc.highlight(lastStyle())
            backend.settings.notesShown = true
        } else if (doc.selectedMark !== "") {
            backend.settings.notesShown = true
            notesPane.edit("note")
        } else {
            win.say(qsTr("Select some text or a mark first."))
        }
    }

    onDocChanged: {
        if (shown && shown !== doc && shown.ready)
            shown.view = { mode: mode, scale: ratio, spot: place(keptY, shown) }
        shown = doc
        placed = null
        if (doc !== null)
            restore()
    }
    function restore() {
        if (!ready || flick.width <= 0 || flick.height <= 0)
            return
        placed = doc
        const view = doc.view
        if (view.spot !== undefined) {
            mode = view.mode
            ratio = mode === "custom" ? view.scale : fitted(mode)
            moveTo(view.spot.page, view.spot.y, 0)
        } else {
            const page = doc.page
            mode = backend.settings.pageFit
            ratio = fitted(mode)
            moveTo(page, 0, gap)
            doc.page = page
        }
        drawn = ratio
        flick.contentX = Math.max(0, (flick.contentWidth - flick.width) / 2)
    }
    onPresentingChanged: Qt.callLater(() => {
        mode = presenting ? "page" : backend.settings.pageFit
        if (ready)
            goToPage(doc.page, false)
        refit()
    })

    Connections {
        target: pane.doc
        function onLoaded() { if (pane.placed !== pane.doc) pane.restore(); flow.restart() }
        function onGoTo(page, y) { pane.show(page, y) }
        function onSelectedMarkChanged() { bar.settle() }
        function onSelectionChanged() { if (!pane.doc.hasSelection) bar.settle() }
    }
    Timer { id: settle; interval: 90; onTriggered: pane.drawn = pane.ratio }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            visible: !pane.presenting
            color: theme.background

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                spacing: 2

                IconBtn { glyph: "contents"; chosen: pane.contents; tip: qsTr("Contents"); onClicked: win.run("toggleContents") }
                IconBtn { glyph: "search"; tip: qsTr("Find in this paper"); onClicked: win.run("findInDocument") }
                Item { Layout.preferredWidth: 6 }
                Field {
                    id: pageField
                    objectName: "pageField"
                    Layout.preferredWidth: 58
                    implicitHeight: 28
                    horizontalAlignment: Text.AlignHCenter
                    enabled: pane.ready
                    text: pane.ready ? pane.doc.pageLabel(pane.doc.page) : ""
                    onAccepted: {
                        const page = pane.doc.pageForLabel(text)
                        if (page >= 0)
                            pane.goToPage(page, true)
                        else
                            win.say(qsTr("There is no page %1.").arg(text))
                        text = Qt.binding(() => pane.ready ? pane.doc.pageLabel(pane.doc.page) : "")
                        pane.focusPages()
                    }
                    Keys.onEscapePressed: { text = Qt.binding(() => pane.ready ? pane.doc.pageLabel(pane.doc.page) : ""); pane.focusPages() }
                    onActiveFocusChanged: if (activeFocus) selectAll()
                }
                Label { text: pane.ready ? qsTr("of %1").arg(pane.doc.pageCount) : ""; font.pixelSize: 12; opacity: 0.6; Layout.leftMargin: 4 }
                Item { Layout.fillWidth: true }

                IconBtn { glyph: "minus"; tip: qsTr("Zoom out"); onClicked: pane.zoom(1 / 1.15) }
                Label { Layout.preferredWidth: 42; horizontalAlignment: Text.AlignHCenter; text: qsTr("%1%").arg(Math.round(pane.ratio * 7200 / 96)); font.pixelSize: 12; opacity: 0.7; visible: pane.width > 620 }
                IconBtn { glyph: "plus"; tip: qsTr("Zoom in"); onClicked: pane.zoom(1.15) }
                IconBtn { glyph: "width"; chosen: pane.mode === "width"; tip: qsTr("Fit the width"); onClicked: pane.fit("width") }
                IconBtn { glyph: "page"; chosen: pane.mode === "page"; tip: qsTr("Fit the page"); onClicked: pane.fit("page") }
                IconBtn {
                    glyph: "colour"
                    tip: qsTr("Page colour")
                    chosen: backend.settings.pageColour !== "normal"
                    onClicked: colourMenu.popup(this, 0, height)
                    Menu {
                        id: colourMenu
                        Repeater {
                            model: [{ id: "normal", text: qsTr("Normal") }, { id: "sepia", text: qsTr("Sepia") }, { id: "tint", text: qsTr("Dark tint") }, { id: "night", text: qsTr("White on black") }]
                            delegate: MenuItem {
                                required property var modelData
                                text: modelData.text
                                checkable: true
                                checked: backend.settings.pageColour === modelData.id
                                onTriggered: backend.settings.pageColour = modelData.id
                            }
                        }
                    }
                }
                Item { Layout.fillWidth: true }

                BusyIndicator { visible: pane.ready && pane.doc.saving; running: visible; implicitWidth: 22; implicitHeight: 22; padding: 0 }
                IconBtn { glyph: "undo"; enabled: pane.ready && pane.doc.canUndo; tip: qsTr("Undo"); onClicked: pane.doc.undo(); visible: pane.width > 560 }
                IconBtn {
                    objectName: "arm"
                    glyph: "pen"
                    visible: pane.width > 520
                    enabled: pane.ready && pane.doc.canMark
                    chosen: pane.armed !== ""
                    tint: pane.armedStyle ? pane.armedStyle.colour : theme.foreground
                    tip: qsTr("Mark every selection as it is made")
                    onClicked: win.run("armHighlighter")
                    Rectangle { visible: pane.armedStyle !== undefined; anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter; bottomMargin: 2 } width: 18; height: 3; color: pane.armedStyle ? pane.armedStyle.colour : "transparent" }
                }
                IconBtn { glyph: "bookmark"; chosen: pane.ready && backend.bookmarks.some(mark => mark.page === pane.doc.page); tip: qsTr("Bookmark this page"); onClicked: backend.toggleBookmark() }
                IconBtn { glyph: "spark"; visible: backend.settings.aiEnabled; tip: qsTr("Ask AI about this paper"); onClicked: win.run("askPaper") }
                IconBtn { glyph: "screen"; tip: qsTr("Presentation"); onClicked: win.run("presentation"); visible: pane.width > 560 }
                IconBtn { glyph: "notes"; chosen: pane.notes; tip: qsTr("Notes"); onClicked: win.run("toggleNotes") }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: theme.line }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ContentsRail {
                id: contentsPane
                anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                width: pane.contents ? Math.min(backend.settings.contentsWidth, parent.width * 0.4) : 0
                visible: pane.contents
                doc: pane.doc
                onPageChosen: page => { pane.goToPage(page, true); pane.focusPages() }
                onLeave: pane.focusPages()
            }
            Splitter { key: "contentsWidth"; visible: pane.contents; anchors { left: contentsPane.right; leftMargin: -4; top: parent.top; bottom: parent.bottom } }

            Rectangle {
                id: desk
                anchors { left: contentsPane.right; right: notesPane.left; top: parent.top; bottom: parent.bottom }
                color: pane.presenting ? "black" : theme.sunken
                clip: true

                Flickable {
                    id: flick
                    objectName: "pages"
                    anchors.fill: parent
                    focus: true
                    boundsBehavior: Flickable.StopAtBounds
                    acceptedButtons: Qt.NoButton
                    pixelAligned: true
                    contentWidth: pane.ready ? Math.max(width, pane.doc.widest * pane.ratio + (pane.presenting ? 0 : 32)) : width
                    contentHeight: pane.ready ? pane.doc.revision * 0 + pane.doc.pageTop(pane.doc.pageCount, pane.ratio, pane.gap) : height
                    ScrollBar.vertical: ScrollBar { visible: !pane.presenting && size < 1 }
                    ScrollBar.horizontal: ScrollBar { visible: !pane.presenting && size < 1 }

                    readonly property int first: pane.ready ? Math.max(0, pane.doc.pageAt(contentY, pane.ratio, pane.gap)) : 0
                    readonly property int needed: pane.ready ? pane.doc.pageAt(contentY + height, pane.ratio, pane.gap) - first + 2 : 0
                    property int slots: 3
                    onNeededChanged: if (needed > slots) slots = needed
                    onContentYChanged: {
                        if (pane.doc === pane.shown)
                            pane.keptY = contentY
                        track.start()
                        flow.restart()
                    }
                    onWidthChanged: pane.placed !== pane.doc ? pane.restore() : pane.refit()
                    onHeightChanged: if (pane.placed !== pane.doc) pane.restore(); else if (pane.mode === "page") pane.refit()

                    Timer {
                        id: flow
                        interval: 180
                        onTriggered: if (pane.ready && !pane.presenting) notesPane.flow(pane.place(flick.contentY), pane.place(flick.contentY + flick.height))
                    }
                    Timer {
                        id: track
                        interval: 60
                        onTriggered: {
                            if (!pane.ready || pane.presenting)
                                return
                            const bottom = flick.contentHeight - flick.height
                            const ended = flick.contentY > 2 && flick.contentY >= bottom - 2 && pane.doc.pageAt(flick.contentY + flick.height, pane.ratio, pane.gap) - flick.first < 2
                            pane.doc.page = ended ? pane.doc.pageCount - 1 : pane.doc.pageAt(flick.contentY + flick.height * 0.35, pane.ratio, pane.gap)
                        }
                    }

                    Keys.onPressed: event => {
                        const page = flick.height * 0.9
                        event.accepted = true
                        if (!pane.ready)
                            event.accepted = false
                        else if (pane.presenting && [Qt.Key_Right, Qt.Key_Down, Qt.Key_PageDown, Qt.Key_Space, Qt.Key_Return].includes(event.key) && !(event.modifiers & Qt.ShiftModifier))
                            pane.turn(1)
                        else if (pane.presenting && [Qt.Key_Left, Qt.Key_Up, Qt.Key_PageUp, Qt.Key_Space, Qt.Key_Backspace].includes(event.key))
                            pane.turn(-1)
                        else if (event.key === Qt.Key_Down)
                            pane.nudge(0, 1)
                        else if (event.key === Qt.Key_Up)
                            pane.nudge(0, -1)
                        else if (event.key === Qt.Key_PageDown || (event.key === Qt.Key_Space && !(event.modifiers & Qt.ShiftModifier)))
                            pane.scrollBy(page)
                        else if (event.key === Qt.Key_PageUp || event.key === Qt.Key_Space)
                            pane.scrollBy(-page)
                        else if (event.key === Qt.Key_Right || event.key === Qt.Key_Left) {
                            const way = event.key === Qt.Key_Right ? 1 : -1
                            if (backend.settings.leftRightTurnsPages && flick.contentWidth <= flick.width + 1)
                                pane.turn(way)
                            else
                                pane.nudge(way, 0)
                        } else
                            event.accepted = false
                    }

                    WheelHandler {
                        acceptedModifiers: Qt.ControlModifier
                        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        onWheel: event => pane.zoom(Math.pow(1.0015, event.angleDelta.y), point.position.y - flick.contentY)
                    }
                    PinchHandler {
                        target: null
                        onScaleChanged: delta => pane.zoom(delta, centroid.position.y - flick.contentY)
                    }

                    Repeater {
                        model: flick.slots
                        delegate: Rectangle {
                            id: sheet
                            required property int index
                            readonly property int page: flick.first + ((index - flick.first) % flick.slots + flick.slots) % flick.slots
                            readonly property bool real: pane.ready && page < pane.doc.pageCount
                            readonly property size points: real && pane.doc.revision > 0 ? pane.doc.pageSize(page) : Qt.size(1, 1)
                            readonly property var marksHere: real ? pane.doc.marks.filter(mark => mark.page === page) : []
                            property int drawnPage: -1

                            visible: real && (!pane.presenting || page === pane.doc.page)
                            x: Math.round((flick.contentWidth - width) / 2)
                            y: real && pane.doc.revision > 0 ? Math.round(pane.doc.pageTop(page, pane.ratio, pane.gap)) + (pane.presenting ? Math.max(0, (flick.height - height) / 2) : 0) : 0
                            width: Math.round(points.width * pane.ratio)
                            height: Math.round(points.height * pane.ratio)
                            color: win.pageColour
                            onPageChanged: if (real && pane.doc) pane.doc.wantPage(page)
                            onRealChanged: if (real && pane.doc) pane.doc.wantPage(page)
                            Component.onCompleted: if (real && pane.doc) pane.doc.wantPage(page)
                            Connections { target: pane.doc; function onLoaded() { if (sheet.real) pane.doc.wantPage(sheet.page) } }

                            Image {
                                anchors.fill: parent
                                asynchronous: true
                                cache: false
                                retainWhileLoading: true
                                visible: sheet.drawnPage === sheet.page
                                source: sheet.real && pane.doc.revision > 0 ? pane.doc.pageSource(sheet.page, pane.drawn * Screen.devicePixelRatio, backend.settings.pageColour) : ""
                                onStatusChanged: if (status === Image.Ready) sheet.drawnPage = sheet.page
                            }

                            Repeater {
                                model: sheet.real && pane.doc.hits.length > 0 && pane.doc.hit > -2 ? pane.doc.hitRects(sheet.page) : []
                                delegate: Rectangle {
                                    required property var modelData
                                    x: modelData.x * pane.ratio; y: modelData.y * pane.ratio
                                    width: modelData.width * pane.ratio; height: modelData.height * pane.ratio
                                    color: modelData.current ? "#ff8c00" : "#ffd000"
                                    opacity: modelData.current ? 0.5 : 0.35
                                }
                            }
                            Repeater {
                                model: sheet.real ? pane.rectsOf(pane.doc.pending.filter(mark => mark.page === sheet.page)) : []
                                delegate: Rectangle {
                                    required property var modelData
                                    x: modelData.rect.x * pane.ratio; y: modelData.rect.y * pane.ratio
                                    width: modelData.rect.width * pane.ratio; height: modelData.rect.height * pane.ratio
                                    color: modelData.colour
                                    opacity: 0.45
                                }
                            }
                            Repeater {
                                model: sheet.real && pane.doc.selectionRevision >= 0 && pane.doc.textRevision >= 0 ? pane.doc.selectionRects(sheet.page) : []
                                delegate: Rectangle {
                                    required property var modelData
                                    x: modelData.x * pane.ratio; y: modelData.y * pane.ratio
                                    width: modelData.width * pane.ratio; height: modelData.height * pane.ratio
                                    color: "#3b82f6"
                                    opacity: 0.32
                                }
                            }
                            Repeater {
                                model: pane.rectsOf(sheet.marksHere.filter(mark => mark.id === pane.doc.selectedMark))
                                delegate: Rectangle {
                                    required property var modelData
                                    x: modelData.rect.x * pane.ratio - 2; y: modelData.rect.y * pane.ratio - 2
                                    width: modelData.rect.width * pane.ratio + 4; height: modelData.rect.height * pane.ratio + 4
                                    color: "transparent"
                                    border.color: "#3b82f6"
                                    border.width: 1.5
                                    radius: 2
                                }
                            }
                            Repeater {
                                model: pane.presenting ? [] : sheet.marksHere.filter(mark => mark.note !== "" || mark.replies.length > 0)
                                delegate: Rectangle {
                                    id: flag
                                    required property var modelData
                                    z: 12
                                    x: sheet.width - width - 4
                                    y: modelData.rects[0].y * pane.ratio
                                    width: 20
                                    height: 20
                                    radius: 4
                                    color: modelData.colour
                                    border.color: "#40000000"
                                    Glyph { anchors.centerIn: parent; name: "notes"; width: 13; height: 13; color: "#202020" }
                                    HoverHandler { id: flagHover; cursorShape: Qt.PointingHandCursor }
                                    TapHandler { onTapped: { pane.doc.clearSelection(); pane.doc.selectedMark = flag.modelData.id; backend.settings.notesShown = true } }
                                    ToolTip.visible: flagHover.hovered
                                    ToolTip.delay: 250
                                    ToolTip.text: [flag.modelData.note].concat(flag.modelData.replies.map(reply => (reply.author !== "" ? reply.author + ": " : "") + reply.text)).filter(text => text !== "").join("\n\n")
                                }
                            }
                        }
                    }

                    MouseArea {
                        id: hand
                        objectName: "hand"
                        width: flick.contentWidth
                        height: flick.contentHeight
                        z: 5
                        enabled: pane.ready && !pane.presenting
                        hoverEnabled: true
                        preventStealing: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        property point pressedAt: Qt.point(0, 0)
                        property bool moved: false
                        property int clicks: 0
                        property real lastPress: 0

                        function spot(x, y) {
                            const page = pane.doc.pageAt(y, pane.ratio, pane.gap)
                            const wide = Math.round(pane.doc.pageSize(page).width * pane.ratio)
                            return { page: page, x: (x - Math.round((flick.contentWidth - wide) / 2)) / pane.ratio, y: (y - Math.round(pane.doc.pageTop(page, pane.ratio, pane.gap))) / pane.ratio }
                        }
                        onPressed: mouse => {
                            flick.forceActiveFocus()
                            if (mouse.button === Qt.RightButton)
                                return
                            const at = spot(mouse.x, mouse.y)
                            const now = Date.now()
                            const near = Math.abs(mouse.x - pressedAt.x) + Math.abs(mouse.y - pressedAt.y) < 6
                            clicks = near && now - lastPress < 400 ? clicks % 3 + 1 : 1
                            lastPress = now
                            pressedAt = Qt.point(mouse.x, mouse.y)
                            moved = false
                            bar.visible = false
                            if (mouse.modifiers & Qt.ShiftModifier && pane.doc.hasSelection) {
                                pane.doc.extendSelection(at.page, at.x, at.y)
                                moved = true
                            } else if (clicks > 1) {
                                pane.doc.selectedMark = ""
                                pane.doc.beginSelection(at.page, at.x, at.y, clicks)
                                moved = true
                            } else {
                                pane.doc.beginSelection(at.page, at.x, at.y, 1)
                            }
                        }
                        onPositionChanged: mouse => {
                            const at = spot(mouse.x, mouse.y)
                            if (!(mouse.buttons & Qt.LeftButton)) {
                                const link = pane.doc.linkAt(at.page, at.x, at.y)
                                cursorShape = link.page !== undefined || pane.doc.markAt(at.page, at.x, at.y) !== "" ? Qt.PointingHandCursor : pane.doc.overText(at.page, at.x, at.y) ? Qt.IBeamCursor : Qt.ArrowCursor
                                return
                            }
                            if (!moved && Math.abs(mouse.x - pressedAt.x) + Math.abs(mouse.y - pressedAt.y) < 4)
                                return
                            if (!moved)
                                pane.doc.selectedMark = ""
                            moved = true
                            pane.doc.extendSelection(at.page, at.x, at.y)
                            const y = mouse.y - flick.contentY
                            drift.speed = y < 24 ? y - 24 : y > flick.height - 24 ? y - flick.height + 24 : 0
                        }
                        onReleased: mouse => {
                            drift.speed = 0
                            if (mouse.button === Qt.RightButton) {
                                const at = spot(mouse.x, mouse.y)
                                const id = pane.doc.markAt(at.page, at.x, at.y)
                                if (id !== "" && !pane.doc.hasSelection)
                                    pane.doc.selectedMark = id
                                pageMenu.popup()
                                return
                            }
                            if (moved) {
                                if (pane.armed !== "" && pane.doc.hasSelection)
                                    pane.doc.highlight(pane.armed)
                                else
                                    bar.settle()
                                return
                            }
                            pane.doc.clearSelection()
                            const at = spot(mouse.x, mouse.y)
                            const id = pane.doc.markAt(at.page, at.x, at.y)
                            const link = pane.doc.linkAt(at.page, at.x, at.y)
                            pane.doc.selectedMark = id
                            if (id !== "" && backend.settings.openNotesOnMark)
                                backend.settings.notesShown = true
                            else if (id === "" && link.uri)
                                backend.openLink(link.uri)
                            else if (id === "" && link.page >= 0)
                                pane.goToPage(link.page, true)
                        }
                        Timer {
                            id: drift
                            property real speed: 0
                            interval: 16
                            repeat: true
                            running: speed !== 0 && hand.pressed
                            onTriggered: {
                                pane.scrollBy(speed * 0.5)
                                const at = hand.spot(hand.mouseX, Math.max(flick.contentY, Math.min(hand.mouseY, flick.contentY + flick.height)))
                                pane.doc.extendSelection(at.page, at.x, at.y)
                            }
                        }
                    }

                    MarkBar {
                        id: bar
                        objectName: "markBar"
                        z: 20
                        visible: false
                        doc: pane.doc
                        onNoteWanted: pane.writeNote()
                        onAskWanted: win.run("askAI")
                        onStylesWanted: win.openSettings("highlighters")

                        function settle() {
                            visible = false
                            if (!pane.ready || !backend.settings.selectionPalette || pane.presenting)
                                return
                            const mark = pane.doc.mark(pane.doc.selectedMark)
                            onMark = !pane.doc.hasSelection && mark.id !== undefined
                            if (!pane.doc.hasSelection && !onMark || onMark && !pane.doc.canMark)
                                return
                            currentStyle = onMark ? mark.styleId : ""
                            const last = onMark ? mark.rects[mark.rects.length - 1] : null
                            const page = onMark ? mark.page : pane.doc.selectionPage()
                            const end = onMark ? Qt.point(last.x + last.width, last.y + last.height) : pane.doc.selectionEnd()
                            const wide = pane.doc.pageSize(page).width * pane.ratio
                            const right = (flick.contentWidth - wide) / 2 + end.x * pane.ratio
                            const top = pane.doc.pageTop(page, pane.ratio, pane.gap) + end.y * pane.ratio + 8
                            x = Math.max(flick.contentX + 8, Math.min(right - width / 2, flick.contentX + flick.width - width - 16))
                            above = top + height + 34 > flick.contentY + flick.height && top - height - 74 > flick.contentY
                            y = above ? top - height - 40 : top
                            visible = true
                        }
                    }
                }

                Menu {
                    id: pageMenu
                    MenuItem { text: qsTr("Copy the text"); enabled: pane.ready && (pane.doc.hasSelection || pane.doc.selectedMark !== ""); onTriggered: win.run("copyText") }
                    MenuItem { text: qsTr("Write a note"); enabled: pane.ready && (pane.doc.hasSelection || pane.doc.selectedMark !== ""); onTriggered: pane.writeNote() }
                    MenuItem { text: qsTr("Ask AI"); enabled: pane.ready && backend.settings.aiEnabled && (pane.doc.hasSelection || pane.doc.selectedMark !== ""); onTriggered: win.run("askAI") }
                    MenuItem { text: qsTr("Bookmark this page"); onTriggered: backend.toggleBookmark() }
                    MenuItem { text: qsTr("Show in the file manager"); onTriggered: backend.showInFiles(pane.doc.path) }
                }

                Label {
                    anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter; margins: 12 }
                    visible: pane.ready && !pane.presenting && pane.doc.whyNoMarks !== "" && pane.doc.hasSelection
                    text: visible ? pane.doc.whyNoMarks : ""
                    padding: 8
                    font.pixelSize: 12
                    background: Rectangle { color: theme.background; border.color: theme.line; radius: Math.min(6, theme.radius) }
                }

                ColumnLayout {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 40, 360)
                    visible: pane.doc !== null && !pane.ready
                    spacing: 12
                    BusyIndicator { Layout.alignment: Qt.AlignHCenter; running: visible; visible: pane.doc !== null && pane.doc.error === "" && !pane.doc.locked }
                    Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        visible: text !== ""
                        text: !pane.doc ? "" : pane.doc.locked ? qsTr("This paper has a password.") : pane.doc.error !== "" ? qsTr("This file can't be read as a PDF. %1").arg(pane.doc.error) : ""
                    }
                    Field {
                        id: password
                        Layout.fillWidth: true
                        visible: pane.doc !== null && pane.doc.locked
                        echoMode: TextInput.Password
                        hint: qsTr("Password")
                        onAccepted: { backend.addPassword(text, keep.checked); text = "" }
                    }
                    CheckBox { id: keep; visible: password.visible; text: qsTr("Keep it in the keyring"); checked: true; font.pixelSize: 12 }
                }
            }

            Splitter { key: "notesWidth"; fromRight: true; visible: pane.notes; anchors { right: notesPane.left; rightMargin: -4; top: parent.top; bottom: parent.bottom } }
            NotesRail {
                id: notesPane
                anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
                width: pane.notes ? Math.min(backend.settings.notesWidth, parent.width * 0.5) : 0
                visible: pane.notes
                doc: pane.doc
                onLeave: pane.focusPages()
            }
        }
    }
}
