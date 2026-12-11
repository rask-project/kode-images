pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Basic as Basic
import QtQuick.Templates as T
import QtQuick.Dialogs
import QtQuick.Layouts

import Kode.Sdk
import Rask.Controls
import Rask.Platform

// An SVG's preview in its split (its text a toggle away: View > Show
// Source), redrawn as it is edited, sharp at any zoom; an editor over it
// (docs/SVG.md). Each change is an edit of the text: Kode's Undo, Save.
FocusScope {
    id: root

    // Kode's: the document (`viewer.document`) and View's zoom.
    property ViewerRef viewer
    property bool fitting: true
    property real zoom: 1
    property bool inspecting: true
    // "choose", "rect", "ellipse", "line", "text".
    property string tool: "choose"
    property string background: "checker"
    property bool grid: true
    property bool snapping: true
    property bool rulers: false
    property point pointer: Qt.point(-1, -1)
    property bool measuring: false
    property real inspectorWidth: Number(Plugin.setting("svgInspectorWidth")) || 260
    // Drawn by macOS: CSS and filters Qt's renderer leaves out.
    property bool systemDrawing: false

    readonly property real margin: 24
    readonly property size imageSize: Qt.size(Math.max(1, svgModel.imageSize.width), Math.max(1, svgModel.imageSize.height))
    readonly property real fitZoom: Math.min((flick.width - 2 * margin) / imageSize.width, (flick.height - 2 * margin) / imageSize.height)
    readonly property real shownZoom: fitting ? Math.max(fitZoom, 0.01) : zoom
    readonly property list<real> steps: [0.05, 0.1, 0.25, 0.33, 0.5, 0.67, 0.75, 1, 1.5, 2, 3, 4, 6, 8, 12, 16, 24, 32, 64]
    readonly property point origin: Qt.point(stage.x - flick.contentX, stage.y - flick.contentY)

    function zoomBy(step: int) {
        const center = Qt.point(flick.width / 2, flick.height / 2);
        if (step === 0) {
            zoomAt(1, center);
            return;
        }
        const now = shownZoom;
        const next = step > 0 ? steps.find(value => value > now * 1.001) ?? 64 : [...steps].reverse().find(value => value < now * 0.999) ?? 0.05;
        zoomAt(next, center);
    }

    // Zooms to `value`, the image's point under `point` (in the view) staying there.
    function zoomAt(value: real, point: point) {
        const before = shownZoom;
        const next = Math.max(0.02, Math.min(64, value));
        const imageX = (flick.contentX + point.x - stage.x) / before;
        const imageY = (flick.contentY + point.y - stage.y) / before;
        fitting = false;
        zoom = next;
        flick.returnToBounds();
        const stageX = Math.max(margin, (flick.width - imageSize.width * next) / 2);
        const stageY = Math.max(margin, (flick.height - imageSize.height * next) / 2);
        flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, imageX * next + stageX - point.x));
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, imageY * next + stageY - point.y));
    }

    // A point of the view (`flick`'s) in the image.
    function imagePoint(point: point): point {
        return Qt.point((flick.contentX + point.x - stage.x) / shownZoom, (flick.contentY + point.y - stage.y) / shownZoom);
    }

    function fit() {
        fitting = true;
        flick.contentX = 0;
        flick.contentY = 0;
    }

    // A color for the elements chosen (`property`), or in place of `from` everywhere.
    function pickColor(property: string, from: color) {
        colorDialog.property = property;
        colorDialog.from = from;
        colorDialog.selectedColor = from;
        colorDialog.open();
    }

    function inside(area: rect, point: point): bool {
        return area.width >= 0 && point.x >= area.x && point.x <= area.x + area.width && point.y >= area.y && point.y <= area.y + area.height;
    }

    // The editor's keys, taken before Kode's menus while the preview has the focus.
    // The chosen text's content typed where it is drawn.
    function editText() {
        if (!svgModel.hasContent)
            return;
        textEditor.text = svgModel.selectedContent;
        textEditor.visible = true;
        textEditor.forceActiveFocus();
        textEditor.selectAll();
    }

    // What a key does in the editor, before Kode's menus (which would take it while the preview has the focus);
    // null: nothing.
    function command(event: KeyEvent): var {
        if (textEditor.visible)
            return null;
        const mods = event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier | Qt.AltModifier | Qt.MetaModifier);
        const cmd = mods === Qt.ControlModifier, cmdShift = mods === (Qt.ControlModifier | Qt.ShiftModifier);
        const chosen = svgModel.selection.length > 0;
        if (chosen && (mods & (Qt.ControlModifier | Qt.MetaModifier)) === 0) {
            if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace)
                return () => svgModel.editingPath && svgModel.pathNode >= 0 ? svgModel.removePathNode() : svgModel.removeSelected();
            const by = root.arrow(event);
            if (by.x !== 0 || by.y !== 0)
                return () => svgModel.moveSelected(by);
        }
        switch (event.key) {
        case Qt.Key_C:
            return cmd && chosen ? () => svgModel.copy() : null;
        case Qt.Key_X:
            return cmd && chosen ? () => svgModel.cut() : null;
        case Qt.Key_V:
            return cmd ? () => svgModel.paste() : null;
        case Qt.Key_A:
            return cmd ? () => svgModel.chooseAll() : null;
        case Qt.Key_D:
            return cmd && chosen ? () => svgModel.duplicate() : null;
        case Qt.Key_G:
            if (cmd && svgModel.canGroup)
                return () => svgModel.group();
            return cmdShift && svgModel.canUngroup ? () => svgModel.ungroup() : null;
        case Qt.Key_BracketRight:
            return chosen && (cmd || cmdShift) ? () => svgModel.reorder(cmd ? 1 : 1000) : null;
        case Qt.Key_BracketLeft:
            return chosen && (cmd || cmdShift) ? () => svgModel.reorder(cmd ? -1 : -1000) : null;
        }
        return null;
    }

    function arrow(event: KeyEvent): point {
        const step = (event.modifiers & Qt.ShiftModifier) ? 10 : 1;
        switch (event.key) {
        case Qt.Key_Left:
            return Qt.point(-step, 0);
        case Qt.Key_Right:
            return Qt.point(step, 0);
        case Qt.Key_Up:
            return Qt.point(0, -step);
        case Qt.Key_Down:
            return Qt.point(0, step);
        }
        return Qt.point(0, 0);
    }

    // A single key: the tools, as in drawing apps.
    function toolKey(event: KeyEvent): bool {
        if ((event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) !== 0)
            return false;
        if ((event.modifiers & Qt.ShiftModifier) !== 0) {
            if (svgModel.selection.length === 0 || (event.key !== Qt.Key_H && event.key !== Qt.Key_V))
                return false;
            svgModel.flip(event.key === Qt.Key_H);
            return true;
        }
        const tools = {
            [Qt.Key_V]: "choose",
            [Qt.Key_R]: "rect",
            [Qt.Key_O]: "ellipse",
            [Qt.Key_L]: "line",
            [Qt.Key_T]: "text"
        };
        if (tools[event.key] === undefined)
            return false;
        tool = tools[event.key];
        return true;
    }

    focus: true
    Keys.onShortcutOverride: event => event.accepted = root.command(event) !== null
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Alt) {
            root.measuring = true;
            return;
        }
        const action = root.command(event);
        if (action !== null) {
            action();
            event.accepted = true;
            return;
        }
        if (root.toolKey(event)) {
            event.accepted = true;
            return;
        }
        if (event.key === Qt.Key_Escape) {
            if (svgModel.editingPath)
                svgModel.editingPath = false;
            else if (root.tool !== "choose")
                root.tool = "choose";
            else
                svgModel.selectParent();
            event.accepted = true;
            return;
        }
        if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
            svgModel.chooseNext(event.key === Qt.Key_Backtab ? -1 : 1);
            event.accepted = true;
            return;
        }
        if (event.key === Qt.Key_Return && svgModel.hasContent) {
            root.editText();
            event.accepted = true;
            return;
        }
        if (event.key === Qt.Key_Return && svgModel.isPath) {
            svgModel.editingPath = !svgModel.editingPath;
            event.accepted = true;
            return;
        }
    }
    Keys.onReleased: event => {
        if (event.key === Qt.Key_Alt)
            root.measuring = false;
    }

    SvgModel {
        id: svgModel

        document: root.viewer ? root.viewer.document : null
        view: Workspace.activeView
        onFailed: message => notice.text = message
        onExported: error => notice.text = error
    }
    // The source's caret, in another split, chooses the element it is in.
    Connections {
        target: Workspace.activeView

        function onSelectionChanged() {
            if (!root.activeFocus)
                svgModel.followSource();
        }
    }
    Connections {
        target: root.viewer

        function onZoomRequested(step: int) {
            root.zoomBy(step);
        }
    }

    SvgBar {
        id: bar

        anchors.left: parent.left
        anchors.right: parent.right
        viewer: root
        svg: svgModel
    }

    // The tools, at the left.
    Rectangle {
        id: tools

        anchors.top: bar.bottom
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        width: 36
        color: Qt.alpha(SystemColors.label, 0.03)

        Rectangle {
            anchors.right: parent.right
            width: 1
            height: parent.height
            color: Qt.alpha(SystemColors.label, 0.1)
        }
        ColumnLayout {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 6
            spacing: 2

            Repeater {
                model: [
                    {
                        tool: "choose",
                        icon: "cursorarrow",
                        tip: qsTr("Choose (V)")
                    },
                    {
                        tool: "rect",
                        icon: "rectangle",
                        tip: qsTr("Rectangle (R)")
                    },
                    {
                        tool: "ellipse",
                        icon: "circle",
                        tip: qsTr("Ellipse (O)")
                    },
                    {
                        tool: "line",
                        icon: "line.diagonal",
                        tip: qsTr("Line (L)")
                    },
                    {
                        tool: "text",
                        icon: "textformat",
                        tip: qsTr("Text (T)")
                    }
                ]

                delegate: BarButton {
                    required property var modelData

                    icon.name: modelData.icon
                    toolTip: modelData.tip
                    checkable: true
                    checked: root.tool === modelData.tool
                    onClicked: {
                        root.tool = modelData.tool;
                        root.forceActiveFocus();
                    }
                }
            }
            BarButton {
                icon.name: "point.topleft.down.to.point.bottomright.curvepath"
                toolTip: qsTr("Edit Points (Return)")
                enabled: svgModel.isPath
                checkable: true
                checked: svgModel.editingPath
                onClicked: {
                    svgModel.editingPath = !svgModel.editingPath;
                    root.forceActiveFocus();
                }
            }
        }
    }

    // The rulers, in the image's units.
    SvgRuler {
        id: topRuler

        anchors.top: bar.bottom
        anchors.left: tools.right
        anchors.leftMargin: root.rulers ? 18 : 0
        anchors.right: flick.right
        height: root.rulers ? 18 : 0
        visible: root.rulers
        horizontal: true
        offset: root.origin.x
        zoom: root.shownZoom
        unitsPerPixel: svgModel.imageSize.width > 0 ? svgModel.viewBox.width / svgModel.imageSize.width : 1
        start: svgModel.viewBox.x
        mark: root.pointer.x
    }
    SvgRuler {
        anchors.top: topRuler.bottom
        anchors.left: tools.right
        anchors.bottom: parent.bottom
        width: root.rulers ? 18 : 0
        visible: root.rulers
        horizontal: false
        offset: root.origin.y
        zoom: root.shownZoom
        unitsPerPixel: svgModel.imageSize.height > 0 ? svgModel.viewBox.height / svgModel.imageSize.height : 1
        start: svgModel.viewBox.y
        mark: root.pointer.y
    }

    Flickable {
        id: flick

        // A drag's press, its point in the image, and what it does: "move", "sweep", "draw".
        property point pressedAt
        property string dragging: ""

        anchors.top: topRuler.bottom
        anchors.left: tools.right
        anchors.leftMargin: root.rulers ? 18 : 0
        anchors.right: inspector.visible ? inspector.left : parent.right
        anchors.bottom: parent.bottom
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        // Scrolled by the wheel and the scroll bars: a drag moves or draws.
        acceptedButtons: Qt.NoButton
        contentWidth: Math.max(width, root.imageSize.width * root.shownZoom + 2 * root.margin)
        contentHeight: Math.max(height, root.imageSize.height * root.shownZoom + 2 * root.margin)
        ScrollBar.vertical: OverlayScrollBar {}
        ScrollBar.horizontal: OverlayScrollBar {}

        Item {
            id: stage

            x: Math.max(root.margin, (flick.width - width) / 2)
            y: Math.max(root.margin, (flick.height - height) / 2)
            width: root.imageSize.width * root.shownZoom
            height: root.imageSize.height * root.shownZoom
            visible: svgModel.ready

            Image {
                anchors.fill: parent
                visible: root.background === "checker"
                source: "checker.svg"
                sourceSize: Qt.size(16, 16)
                fillMode: Image.Tile
                opacity: 0.6
            }
            Rectangle {
                anchors.fill: parent
                visible: root.background !== "checker" && root.background !== "none"
                color: root.background === "white" ? "white" : root.background === "black" ? "black" : (Appearance.dark ? "#1e1e1e" : "#ececec")
            }
        }

        HoverHandler {
            id: hover

            onPointChanged: {
                const at = root.imagePoint(point.position);
                root.pointer = at;
                svgModel.hovered = root.tool === "choose" && flick.dragging === "" ? svgModel.elementAt(at) : -1;
            }
            onHoveredChanged: {
                if (!hovered) {
                    svgModel.hovered = -1;
                    root.pointer = Qt.point(-1, -1);
                }
            }
            cursorShape: root.tool === "choose" ? Qt.ArrowCursor : root.tool === "text" ? Qt.IBeamCursor : Qt.CrossCursor
        }
        WheelHandler {
            acceptedModifiers: Qt.ControlModifier
            onWheel: event => root.zoomAt(root.shownZoom * Math.pow(2, event.angleDelta.y / 480), point.position)
        }
        WheelHandler {
            acceptedModifiers: Qt.AltModifier
            onWheel: event => root.zoomAt(root.shownZoom * Math.pow(2, event.angleDelta.y / 480), point.position)
        }
        PinchHandler {
            target: null
            onScaleChanged: delta => root.zoomAt(root.shownZoom * delta, centroid.position)
        }
        // A right click: the shape there chosen (unless it already is), and what can be done to it.
        TapHandler {
            acceptedButtons: Qt.RightButton
            acceptedModifiers: Qt.KeyboardModifierMask
            onTapped: eventPoint => {
                root.forceActiveFocus();
                const under = svgModel.elementAt(root.imagePoint(eventPoint.position));
                if (under >= 0 && !svgModel.selection.includes(under))
                    svgModel.selected = under;
                root.showContextMenu();
            }
        }
        TapHandler {
            id: tap

            acceptedModifiers: Qt.KeyboardModifierMask
            onTapped: (eventPoint, button) => {
                root.forceActiveFocus();
                const at = root.imagePoint(eventPoint.position);
                if (root.tool === "text") {
                    svgModel.addText(at);
                    root.tool = "choose";
                    root.editText();
                    return;
                }
                if (root.tool !== "choose")
                    return;
                const mods = tap.point.modifiers;
                if (svgModel.editingPath) {
                    svgModel.pathNode = -1;
                    return;
                }
                if ((mods & Qt.AltModifier) !== 0) {
                    svgModel.selected = svgModel.elementBelow(at);
                    return;
                }
                svgModel.choose(svgModel.elementAt(at), (mods & (Qt.ShiftModifier | Qt.ControlModifier)) !== 0);
            }
            onDoubleTapped: eventPoint => {
                const at = root.imagePoint(eventPoint.position);
                if (svgModel.editingPath) {
                    svgModel.insertPathNode(at);
                    return;
                }
                if (svgModel.hasContent && root.inside(svgModel.selectedArea, at)) {
                    root.editText();
                    return;
                }
                if (svgModel.isPath && root.inside(svgModel.selectedArea, at)) {
                    svgModel.editingPath = true;
                    return;
                }
                if (svgModel.selected < 0)
                    root.fitting ? root.zoomAt(Math.max(1, root.fitZoom * 2), eventPoint.position) : root.fit();
            }
        }
        // Choosing: from inside the selection it moves (snapping to the other shapes' edges and centers, or to
        // the pixels); on a shape, that shape chosen and moved; elsewhere a rectangle chooses what it touches.
        // Drawing: a shape from corner to corner (Shift: square). Shown meanwhile, written once when it ends.
        DragHandler {
            id: drag

            target: null
            acceptedModifiers: Qt.KeyboardModifierMask
            onActiveChanged: {
                if (active) {
                    root.forceActiveFocus();
                    svgModel.hovered = -1;
                    flick.pressedAt = root.imagePoint(centroid.pressPosition);
                    if (root.tool !== "choose") {
                        flick.dragging = root.tool === "text" ? "" : "draw";
                        return;
                    }
                    if (svgModel.editingPath) {
                        flick.dragging = "";
                        return;
                    }
                    if (!root.inside(svgModel.selectionBounds, flick.pressedAt)) {
                        const under = svgModel.elementAt(flick.pressedAt);
                        if (under >= 0 && (centroid.modifiers & Qt.ShiftModifier) === 0)
                            svgModel.selected = under;
                    }
                    flick.dragging = root.inside(svgModel.selectionBounds, flick.pressedAt) ? "move" : "sweep";
                    if (flick.dragging === "move")
                        svgModel.beginSnapping();
                    return;
                }
                root.endDrag();
            }
            onTranslationChanged: root.dragTo(root.imagePoint(Qt.point(centroid.pressPosition.x + translation.x, centroid.pressPosition.y + translation.y)), centroid.modifiers)
        }
    }

    function dragTo(at: point, modifiers: int) {
        const from = flick.pressedAt;
        if (flick.dragging === "move") {
            let dx = at.x - from.x, dy = at.y - from.y;
            const bounds = svgModel.selectionBounds;
            overlay.guidesX = [];
            overlay.guidesY = [];
            if (root.snapping && root.grid && overlay.gridShown) {
                dx = Math.round(bounds.x + dx) - bounds.x;
                dy = Math.round(bounds.y + dy) - bounds.y;
            } else if (root.snapping) {
                const snapped = svgModel.snap(Qt.rect(bounds.x + dx, bounds.y + dy, bounds.width, bounds.height), 5 / root.shownZoom);
                dx += snapped.dx;
                dy += snapped.dy;
                overlay.guidesX = snapped.xs;
                overlay.guidesY = snapped.ys;
            }
            if ((modifiers & Qt.ShiftModifier) !== 0)
                Math.abs(dx) > Math.abs(dy) ? dy = 0 : dx = 0;
            svgModel.setLive(Qt.point(dx, dy), Qt.point(1, 1), Qt.point(0, 0), 0);
            return;
        }
        if (flick.dragging === "sweep" || flick.dragging === "draw") {
            let w = at.x - from.x, h = at.y - from.y;
            if (flick.dragging === "draw" && (modifiers & Qt.ShiftModifier) !== 0 && root.tool === "line") {
                // By 45°.
                const length = Math.hypot(w, h), angle = Math.round(Math.atan2(h, w) / (Math.PI / 4)) * (Math.PI / 4);
                w = length * Math.cos(angle);
                h = length * Math.sin(angle);
            } else if (flick.dragging === "draw" && (modifiers & Qt.ShiftModifier) !== 0) {
                const side = Math.max(Math.abs(w), Math.abs(h));
                w = Math.sign(w || 1) * side;
                h = Math.sign(h || 1) * side;
            }
            overlay.sweep = root.tool === "line" ? Qt.rect(from.x, from.y, w, h) : Qt.rect(Math.min(from.x, from.x + w), Math.min(from.y, from.y + h), Math.abs(w), Math.abs(h));
        }
    }

    function endDrag() {
        const sweep = overlay.sweep;
        if (flick.dragging === "move")
            svgModel.commitLive();
        else if (flick.dragging === "sweep")
            svgModel.chooseIn(sweep, (drag.centroid.modifiers & Qt.ShiftModifier) !== 0);
        else if (flick.dragging === "draw" && (Math.abs(sweep.width) > 0.5 || Math.abs(sweep.height) > 0.5)) {
            svgModel.addShape(root.tool, Qt.point(sweep.x, sweep.y), Qt.point(sweep.x + sweep.width, sweep.y + sweep.height));
            root.tool = "choose";
        }
        flick.dragging = "";
        overlay.sweep = Qt.rect(0, 0, 0, 0);
        overlay.guidesX = [];
        overlay.guidesY = [];
    }

    // Drawn over the part in view only: sharp at any zoom without a texture the image's size.
    SvgPreview {
        id: preview

        anchors.fill: flick
        clip: true
        model: svgModel
        zoom: root.shownZoom
        origin: root.origin
        system: root.systemDrawing
    }
    SvgOverlay {
        id: overlay

        anchors.fill: flick
        clip: true
        svg: svgModel
        zoom: root.shownZoom
        origin: root.origin
        grid: root.grid
        snapToGrid: root.snapping
        handles: root.tool === "choose" && !textEditor.visible
        sweepKind: flick.dragging === "sweep" ? "choose" : flick.dragging === "draw" ? root.tool : ""
        measured: root.measuring && svgModel.selection.length > 0 ? svgModel.hovered : -1
    }

    // Over the text being edited: Return or a click away writes it, Shift+Return a new line, Escape leaves it.
    Basic.TextArea {
        id: textEditor

        readonly property rect area: svgModel.selectedArea
        property bool cancelled: false

        function finish() {
            if (!visible)
                return;
            visible = false;
            // Out of the scope's focus too: else focusing the viewer gives it back to this hidden field.
            focus = false;
            if (!cancelled && text !== svgModel.selectedContent)
                svgModel.setContent(text);
            cancelled = false;
            root.forceActiveFocus();
        }

        visible: false
        x: flick.x + root.origin.x + area.x * root.shownZoom - leftPadding
        y: flick.y + root.origin.y + area.y * root.shownZoom - topPadding
        width: Math.max(area.width * root.shownZoom + 24, contentWidth + leftPadding + rightPadding + 16, 80)
        leftPadding: 4
        rightPadding: 4
        topPadding: 2
        bottomPadding: 2
        wrapMode: TextEdit.NoWrap
        font.family: svgModel.value("font-family") || font.family
        // The element's font-size in the view, else from its height.
        font.pixelSize: {
            const size = parseFloat(svgModel.value("font-size"));
            const pixels = size > 0 && svgModel.viewBox.width > 0 ? size * svgModel.imageSize.width / svgModel.viewBox.width * root.shownZoom : area.height * root.shownZoom * 0.8;
            return Math.max(11, pixels);
        }
        color: "black"
        selectByMouse: true
        onActiveFocusChanged: {
            if (!activeFocus)
                finish();
        }
        // Return writes it (the key goes no further); Shift+Return breaks the line.
        Keys.onReturnPressed: event => {
            if ((event.modifiers & Qt.ShiftModifier) !== 0) {
                event.accepted = false;
                return;
            }
            event.accepted = true;
            finish();
        }
        Keys.onEnterPressed: event => {
            event.accepted = true;
            finish();
        }
        Keys.onEscapePressed: event => {
            event.accepted = true;
            cancelled = true;
            finish();
        }

        background: Rectangle {
            color: "white"
            border.width: 1.5
            border.color: SystemColors.controlAccent
            radius: 3
        }
    }

    Label {
        anchors.centerIn: flick
        width: Math.min(implicitWidth, flick.width - 48)
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
        visible: !svgModel.ready && root.viewer !== null && root.viewer.document !== null && !root.viewer.document.loading
        text: svgModel.error !== "" ? qsTr("This SVG cannot be drawn: %1").arg(svgModel.error) : qsTr("This SVG cannot be drawn.")
        color: SystemColors.secondaryLabel
    }
    // The pointer's place in the image's units, and the last message.
    Rectangle {
        anchors.left: flick.left
        anchors.bottom: flick.bottom
        anchors.margins: 8
        width: place.implicitWidth + 14
        height: place.implicitHeight + 6
        radius: height / 2
        visible: svgModel.ready && root.pointer.x >= 0
        color: Appearance.dark ? Qt.rgba(0.17, 0.17, 0.17, 0.85) : Qt.rgba(0.96, 0.96, 0.96, 0.85)

        Label {
            id: place

            readonly property point units: svgModel.toUnits(root.pointer)

            anchors.centerIn: parent
            text: "%1, %2".arg(Math.round(units.x * 10) / 10).arg(Math.round(units.y * 10) / 10)
            color: SystemColors.secondaryLabel
            font.features: {
                "tnum": 1
            }
        }
    }
    Rectangle {
        anchors.horizontalCenter: flick.horizontalCenter
        anchors.bottom: flick.bottom
        anchors.bottomMargin: 12
        width: Math.min(flick.width - 24, message.implicitWidth + 20)
        height: message.implicitHeight + 8
        radius: height / 2
        color: Appearance.dark ? Qt.rgba(0.17, 0.17, 0.17, 0.92) : Qt.rgba(0.96, 0.96, 0.96, 0.92)
        border.color: Qt.alpha(SystemColors.label, 0.12)
        visible: message.text !== ""

        Label {
            id: message

            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width - 20)
            elide: Text.ElideRight
            // Being typed: the last version that could be drawn stays.
            text: notice.text !== "" ? notice.text : svgModel.ready && svgModel.error !== "" ? qsTr("Not well-formed (%1): the last version drawn shows.").arg(svgModel.error) : ""
            color: SystemColors.secondaryLabel
        }
        Item {
            id: notice

            property string text

            Timer {
                running: notice.text !== ""
                interval: 6000
                onTriggered: notice.text = ""
            }
        }
    }

    // The inspector's left edge resizes it; its width is kept.
    Item {
        id: inspectorEdge

        property real startWidth

        anchors.top: inspector.top
        anchors.bottom: inspector.bottom
        x: inspector.x - width / 2
        width: 8
        z: 1
        visible: inspector.visible

        HoverHandler {
            cursorShape: Qt.SizeHorCursor
        }
        DragHandler {
            target: null
            yAxis.enabled: false
            cursorShape: Qt.SizeHorCursor
            onActiveChanged: {
                if (active) {
                    inspectorEdge.startWidth = root.inspectorWidth;
                    return;
                }
                root.Plugin.setSetting("svgInspectorWidth", Math.round(root.inspectorWidth));
            }
            onTranslationChanged: {
                if (active)
                    root.inspectorWidth = Math.max(220, Math.min(root.width * 0.6, inspectorEdge.startWidth - translation.x));
            }
        }
    }

    SvgInspector {
        id: inspector

        anchors.top: bar.bottom
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: root.inspectorWidth
        visible: root.inspecting && svgModel.ready
        svg: svgModel
        onColorRequested: (property, from) => root.pickColor(property, from)
        onActivated: root.forceActiveFocus()
        onContextMenuRequested: root.showContextMenu()
        onStopColorRequested: stop => {
            colorDialog.stop = stop;
            root.pickColor("stop", stop.color);
        }
    }

    ColorDialog {
        id: colorDialog

        // "fill", "stroke", "stop" (`stop`'s) or "" (`from` everywhere).
        property string property
        property color from
        property var stop: null

        title: property === "" ? qsTr("Replace Color") : property === "fill" ? qsTr("Fill") : property === "stop" ? qsTr("Gradient Stop") : qsTr("Stroke")
        onAccepted: {
            if (property === "stop")
                svgModel.setStop(stop.index, stop.offset, selectedColor, stop.opacity);
            else if (property === "")
                svgModel.replaceColor(from, selectedColor);
            else
                svgModel.setColor(property, selectedColor);
        }
    }

    // The right click's menu, made while open.
    function showContextMenu() {
        contextMenu.active = true;
    }
    Loader {
        id: contextMenu

        active: false
        onLoaded: (item as SvgContextMenu).popup()
        sourceComponent: SvgContextMenu {
            svg: svgModel
            onEditTextRequested: root.editText()
            onClosed: Qt.callLater(() => contextMenu.active = false)
        }
    }

    // The sheets, made while shown: over a blur of the viewer.
    component SheetLoader: Loader {
        active: false
        onLoaded: (item as T.Popup).open()
    }
    function showSheet(name: string) {
        if (name === "optimize")
            optimizeSheet.active = true;
        else if (name === "canvas")
            canvasSheet.active = true;
        else if (name === "document")
            documentSheet.active = true;
    }
    SheetLoader {
        id: optimizeSheet

        sourceComponent: SvgOptimizeSheet {
            parent: root
            behind: root
            svg: svgModel
            onClosed: Qt.callLater(() => optimizeSheet.active = false)
        }
    }
    SheetLoader {
        id: canvasSheet

        sourceComponent: SvgCanvasSheet {
            parent: root
            behind: root
            svg: svgModel
            onClosed: Qt.callLater(() => canvasSheet.active = false)
        }
    }
    SheetLoader {
        id: documentSheet

        sourceComponent: SvgDocumentSheet {
            parent: root
            behind: root
            svg: svgModel
            onClosed: Qt.callLater(() => documentSheet.active = false)
        }
    }

    FileDialog {
        id: exportDialog

        // A scale (1, 2, 3), "sizes" or "icns".
        property var kind: 1

        title: kind === "icns" ? qsTr("Export as ICNS") : qsTr("Export as PNG")
        fileMode: FileDialog.SaveFile
        defaultSuffix: kind === "icns" ? "icns" : "png"
        nameFilters: kind === "icns" ? [qsTr("Icon (*.icns)")] : [qsTr("PNG (*.png)")]
        onAccepted: {
            if (kind === "icns")
                svgModel.exportIcns(selectedFile);
            else if (kind === "sizes")
                svgModel.exportSizes(selectedFile);
            else
                svgModel.exportPng(selectedFile, kind);
        }
    }
    function exportAs(kind: var) {
        exportDialog.kind = kind;
        exportDialog.open();
    }
}
