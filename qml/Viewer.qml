pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts

import Kode.Sdk
import Rask.Controls
import Rask.Platform

// An image in a split, instead of the system's app: fit to the split or
// zoomed (View's Bigger/Smaller/Actual Size, ⌘scroll, a pinch, a double
// click), over a checkerboard where it is transparent, an animation played.
// The tools: rotate, flip, straighten, crop, resize, margins and trim,
// adjustments, marks, parts hidden, a color picked; each one undo step
// (Kode's Undo), saved with Kode's Save or exported (icons too).
FocusScope {
    id: root

    // Kode's: the file, and its saving, undo and zoom.
    property ViewerRef viewer
    // "", "crop", "straighten", "adjust", "markup", "redact" or "pick".
    property string tool: ""
    property bool fitting: true
    property real zoom: 1
    property real angle: 0
    property bool pixelate: true
    // The eyedropper's: the last color copied, and what the pointer is on.
    property color picked: "transparent"
    property color hovered: "transparent"

    readonly property real margin: 24
    readonly property size imageSize: imageEditor.size
    readonly property real fitZoom: imageSize.width > 0 && imageSize.height > 0 ? Math.min(1, (flick.width - 2 * margin) / imageSize.width, (flick.height - 2 * margin) / imageSize.height) : 1
    readonly property real shownZoom: fitting ? Math.max(fitZoom, 0.01) : zoom
    readonly property list<real> steps: [0.05, 0.1, 0.25, 0.33, 0.5, 0.67, 0.75, 1, 1.5, 2, 3, 4, 6, 8, 12, 16, 24, 32]
    // The tools whose bar takes the place of the editing buttons.
    readonly property bool modal: tool === "crop" || tool === "straighten" || tool === "markup" || tool === "redact" || tool === "pick"

    // `step`: 1 the next zoom step, -1 the one before, 0 the image's own size (1:1).
    function zoomBy(step: int) {
        if (step === 0) {
            zoomAt(1, Qt.point(flick.width / 2, flick.height / 2));
            return;
        }
        const now = shownZoom;
        const next = step > 0 ? steps.find(value => value > now * 1.001) ?? 32 : [...steps].reverse().find(value => value < now * 0.999) ?? 0.05;
        zoomAt(next, Qt.point(flick.width / 2, flick.height / 2));
    }

    // Zooms to `value`, the image's point under `point` (in the split's view) staying there.
    function zoomAt(value: real, point: point) {
        const before = shownZoom;
        const next = Math.max(0.02, Math.min(32, value));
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

    function fit() {
        fitting = true;
        flick.contentX = 0;
        flick.contentY = 0;
    }

    // Another tool, or none: what the one left had pending is dropped.
    function use(name: string) {
        markup.clear();
        adjust.reset();
        angle = 0;
        tool = tool === name ? "" : name;
        if (tool === "crop") {
            cropRatio.currentIndex = 0;
            crop.reset();
        }
        root.forceActiveFocus();
    }

    // The tool's work, made (Return).
    function finish() {
        if (tool === "crop")
            imageEditor.crop(crop.area);
        else if (tool === "straighten")
            imageEditor.straighten(angle);
        else if (tool === "markup") {
            markup.commitText();
            imageEditor.annotate(markup.marks);
        } else if (tool === "adjust") {
            applyAdjustments();
            return;
        }
        use("");
    }

    // The adjustments as the effect shows them, at the image's size, into the image.
    function applyAdjustments() {
        effect.grabToImage(result => {
            imageEditor.replace(result.image);
            root.use("");
        });
    }

    function notify(text: string) {
        notice.text = text;
    }

    function sizeText(bytes: real): string {
        if (bytes < 1024)
            return qsTr("%1 bytes").arg(bytes);
        if (bytes < 1024 * 1024)
            return qsTr("%1 KB").arg(Math.round(bytes / 1024));
        return qsTr("%1 MB").arg((bytes / (1024 * 1024)).toFixed(1));
    }

    focus: true
    Keys.onEscapePressed: use("")
    Keys.onReturnPressed: finish()
    Keys.onEnterPressed: finish()

    ImageEditor {
        id: imageEditor

        url: root.viewer ? root.viewer.url : ""
        playing: root.visible
        onSaved: error => {
            if (root.viewer)
                root.viewer.saveFinished(error);
        }
        onExported: error => root.notify(error !== "" ? error : qsTr("Exported."))
        onImageChanged: {
            if (root.tool === "crop")
                crop.reset();
        }
    }

    Binding {
        target: root.viewer
        property: "modified"
        value: imageEditor.modified
        when: root.viewer !== null
    }
    // Undo takes back a mark while marking up; the image's steps while no tool holds work of its own.
    Binding {
        target: root.viewer
        property: "canUndo"
        value: root.tool === "markup" ? markup.marks.length > 0 : imageEditor.canUndo && (root.tool === "" || root.tool === "redact" || root.tool === "pick")
        when: root.viewer !== null
    }
    Binding {
        target: root.viewer
        property: "canRedo"
        value: imageEditor.canRedo && (root.tool === "" || root.tool === "redact" || root.tool === "pick")
        when: root.viewer !== null
    }
    Connections {
        target: root.viewer

        function onSaveRequested() {
            imageEditor.save();
        }
        function onUndoRequested() {
            if (root.tool === "markup")
                markup.undo();
            else
                imageEditor.undo();
        }
        function onRedoRequested() {
            imageEditor.redo();
        }
        function onZoomRequested(step: int) {
            root.zoomBy(step);
        }
    }

    component Divider: BarSeparator {
        Layout.leftMargin: 4
        Layout.rightMargin: 4
    }
    component ToolLabel: Label {
        Layout.leftMargin: 4
        Layout.rightMargin: 4
        font.bold: true
    }

    // The tools: what is done to the image, or the options of the tool in use; then how it is shown.
    Rectangle {
        id: bar

        anchors.left: parent.left
        anchors.right: parent.right
        height: 34
        color: Qt.alpha(SystemColors.label, 0.03)

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Qt.alpha(SystemColors.label, 0.1)
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 2

            RowLayout {
                visible: !root.modal && imageEditor.status === ImageEditor.Ready
                spacing: 2

                BarButton {
                    icon.name: "rotate.left"
                    toolTip: qsTr("Rotate Left")
                    onClicked: imageEditor.rotate(-1)
                }
                BarButton {
                    icon.name: "rotate.right"
                    toolTip: qsTr("Rotate Right")
                    onClicked: imageEditor.rotate(1)
                }
                BarButton {
                    icon.name: "arrow.left.and.right.righttriangle.left.righttriangle.right"
                    toolTip: qsTr("Flip Horizontally")
                    onClicked: imageEditor.flip(true)
                }
                BarButton {
                    icon.name: "arrow.up.and.down.righttriangle.up.righttriangle.down"
                    toolTip: qsTr("Flip Vertically")
                    onClicked: imageEditor.flip(false)
                }
                BarButton {
                    icon.name: "level"
                    toolTip: qsTr("Straighten")
                    onClicked: root.use("straighten")
                }
                Divider {}
                BarButton {
                    icon.name: "crop"
                    toolTip: qsTr("Crop")
                    onClicked: root.use("crop")
                }
                BarButton {
                    id: resizeButton

                    icon.name: "arrow.up.left.and.down.right.and.arrow.up.right.and.down.left"
                    toolTip: qsTr("Resize")
                    onClicked: resizePopup.open()
                }
                BarButton {
                    id: canvasButton

                    icon.name: "square.dashed"
                    toolTip: qsTr("Canvas: Margins, Trim")
                    onClicked: canvasPopup.open()
                }
                Divider {}
                BarButton {
                    icon.name: "slider.horizontal.3"
                    toolTip: qsTr("Adjust")
                    checkable: true
                    checked: root.tool === "adjust"
                    onClicked: root.use("adjust")
                }
                BarButton {
                    icon.name: "pencil.tip.crop.circle"
                    toolTip: qsTr("Markup")
                    onClicked: root.use("markup")
                }
                BarButton {
                    icon.name: "eye.slash"
                    toolTip: qsTr("Hide a Part: Pixelate, Black Box")
                    onClicked: root.use("redact")
                }
                BarButton {
                    icon.name: "eyedropper"
                    toolTip: qsTr("Pick a Color")
                    onClicked: root.use("pick")
                }
                Divider {}
                BarButton {
                    icon.name: "circle.lefthalf.filled"
                    toolTip: qsTr("Compare with Saved (hold)")
                    available: imageEditor.modified
                    onPressedChanged: imageEditor.comparing = pressed && imageEditor.modified
                }
                BarButton {
                    icon.name: "arrow.uturn.backward.circle"
                    toolTip: qsTr("Revert to Saved")
                    available: imageEditor.modified
                    onClicked: {
                        if (imageEditor.modified)
                            imageEditor.revert();
                    }
                }
                BarButton {
                    id: exportButton

                    icon.name: "square.and.arrow.up"
                    toolTip: qsTr("Export…")
                    onClicked: exportPopup.open()
                }
            }

            // Crop: the shape, then done or not.
            RowLayout {
                visible: root.tool === "crop"
                spacing: 6

                ToolLabel {
                    text: qsTr("Crop")
                }
                ComboBox {
                    id: cropRatio

                    readonly property list<real> ratios: [0, root.imageSize.height > 0 ? root.imageSize.width / root.imageSize.height : 1, 1, 4 / 3, 3 / 2, 16 / 9, 3 / 4, 9 / 16]

                    implicitWidth: 130
                    focusPolicy: Qt.NoFocus
                    model: [qsTr("Free"), qsTr("Original"), qsTr("Square"), qsTr("4:3"), qsTr("3:2"), qsTr("16:9"), qsTr("3:4"), qsTr("9:16")]
                }
            }

            // Straighten: the angle, the part kept outlined.
            RowLayout {
                visible: root.tool === "straighten"
                spacing: 6

                ToolLabel {
                    text: qsTr("Straighten")
                }
                Slider {
                    Layout.preferredWidth: 220
                    from: -45
                    to: 45
                    stepSize: 0.1
                    value: root.angle
                    onMoved: root.angle = value
                }
                Label {
                    Layout.preferredWidth: 48
                    text: qsTr("%1°").arg(root.angle.toFixed(1))
                    font.features: {
                        "tnum": 1
                    }

                    TapHandler {
                        onTapped: root.angle = 0
                    }
                }
            }

            // Hiding: how, by dragging over it.
            RowLayout {
                visible: root.tool === "redact"
                spacing: 6

                ToolLabel {
                    text: qsTr("Hide a Part")
                }
                SegmentedControl {
                    segments: [qsTr("Pixelate"), qsTr("Black Box")]
                    currentIndex: root.pixelate ? 0 : 1
                    onActivated: index => root.pixelate = index === 0
                }
                Label {
                    Layout.leftMargin: 6
                    text: qsTr("Drag over what to hide.")
                    color: SystemColors.secondaryLabel
                }
            }

            // Markup: the mark, its color and width.
            RowLayout {
                visible: root.tool === "markup"
                spacing: 2

                ToolLabel {
                    text: qsTr("Markup")
                }
                Repeater {
                    model: [
                        {
                            kind: "arrow",
                            icon: "arrow.up.right",
                            title: qsTr("Arrow")
                        },
                        {
                            kind: "box",
                            icon: "rectangle",
                            title: qsTr("Box")
                        },
                        {
                            kind: "ellipse",
                            icon: "circle",
                            title: qsTr("Ellipse")
                        },
                        {
                            kind: "highlight",
                            icon: "highlighter",
                            title: qsTr("Highlight")
                        },
                        {
                            kind: "text",
                            icon: "textformat",
                            title: qsTr("Text")
                        }
                    ]

                    delegate: BarButton {
                        required property var modelData

                        icon.name: modelData.icon
                        toolTip: modelData.title
                        checkable: true
                        checked: markup.kind === modelData.kind
                        onClicked: {
                            markup.commitText();
                            markup.kind = modelData.kind;
                        }
                    }
                }
                Divider {}
                Repeater {
                    model: ["#ff3b30", "#ffcc00", "#34c759", "#0a84ff", "#000000", "#ffffff"]

                    delegate: AbstractButton {
                        id: colorButton

                        required property color modelData

                        implicitWidth: 22
                        implicitHeight: 22
                        focusPolicy: Qt.NoFocus
                        onClicked: markup.color = modelData

                        background: Rectangle {
                            anchors.centerIn: parent
                            width: 16
                            height: 16
                            radius: 8
                            color: colorButton.modelData
                            border.width: Qt.colorEqual(markup.color, colorButton.modelData) ? 2 : 1
                            border.color: Qt.colorEqual(markup.color, colorButton.modelData) ? SystemColors.controlAccent : Qt.alpha(SystemColors.label, 0.3)
                        }
                    }
                }
                Divider {}
                ComboBox {
                    readonly property list<real> widths: [2, 4, 8, 16]

                    implicitWidth: 96
                    focusPolicy: Qt.NoFocus
                    // Relative to the image: a thin line stays visible on a large photo.
                    model: [qsTr("Thin"), qsTr("Medium"), qsTr("Thick"), qsTr("Heavy")]
                    currentIndex: 1
                    onCurrentIndexChanged: markup.size = Math.max(1, widths[currentIndex] * Math.max(1, Math.max(root.imageSize.width, root.imageSize.height) / 1200))
                    Component.onCompleted: markup.size = Math.max(1, widths[currentIndex] * Math.max(1, Math.max(root.imageSize.width, root.imageSize.height) / 1200))
                }
            }

            // The eyedropper: the color under the pointer; a click copies it.
            RowLayout {
                visible: root.tool === "pick"
                spacing: 6

                ToolLabel {
                    text: qsTr("Pick a Color")
                }
                Rectangle {
                    implicitWidth: 18
                    implicitHeight: 18
                    radius: 4
                    color: root.hovered
                    border.color: Qt.alpha(SystemColors.label, 0.3)
                }
                Label {
                    text: root.hovered.a > 0 ? root.hovered.toString().toUpperCase() : qsTr("Click to copy a color.")
                    font.family: "Menlo"
                    color: SystemColors.secondaryLabel
                }
            }

            // Done or not, for every tool with work of its own.
            RowLayout {
                visible: root.tool === "crop" || root.tool === "straighten" || root.tool === "markup"
                spacing: 6

                Button {
                    focusPolicy: Qt.NoFocus
                    text: qsTr("Cancel")
                    onClicked: root.use("")
                }
                Button {
                    focusPolicy: Qt.NoFocus
                    highlighted: true
                    text: root.tool === "crop" ? qsTr("Crop") : root.tool === "straighten" ? qsTr("Straighten") : qsTr("Apply")
                    enabled: root.tool !== "markup" || markup.marks.length > 0 || markup.kind === "text"
                    onClicked: root.finish()
                }
            }
            Button {
                visible: root.tool === "redact" || root.tool === "pick"
                focusPolicy: Qt.NoFocus
                text: qsTr("Done")
                onClicked: root.use("")
            }

            Item {
                Layout.fillWidth: true
            }

            BarButton {
                visible: imageEditor.frames > 1 && !imageEditor.modified
                icon.name: imageEditor.playing ? "pause.fill" : "play.fill"
                toolTip: imageEditor.playing ? qsTr("Pause") : qsTr("Play")
                onClicked: imageEditor.playing = !imageEditor.playing
            }
            // The file's camera and place: saving leaves them out.
            AbstractButton {
                id: metadataTag

                visible: imageEditor.metadata && !root.modal
                implicitWidth: metadataText.implicitWidth + 12
                implicitHeight: 18
                focusPolicy: Qt.NoFocus
                onClicked: metadataMenu.popup(metadataTag, 0, metadataTag.height)

                background: Rectangle {
                    radius: 4
                    color: "transparent"
                    border.color: Qt.alpha(SystemColors.label, metadataTag.hovered ? 0.5 : 0.25)
                }
                contentItem: Label {
                    id: metadataText

                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    text: qsTr("EXIF")
                    font.pixelSize: 10
                    color: SystemColors.secondaryLabel
                }

                HelpTag {
                    text: qsTr("It carries metadata (camera, place): saving or exporting leaves it out.")
                }
            }
            Label {
                Layout.leftMargin: 6
                Layout.rightMargin: 6
                visible: bar.width > 900 || !root.modal && bar.width > 720
                color: SystemColors.secondaryLabel
                font.features: {
                    "tnum": 1
                }
                text: imageEditor.status !== ImageEditor.Ready ? "" : [qsTr("%1 × %2").arg(root.imageSize.width).arg(root.imageSize.height), imageEditor.format, imageEditor.frames > 1 ? qsTr("%1 frames").arg(imageEditor.frames) : "", root.sizeText(imageEditor.fileSize)].filter(part => part !== "").join("  ·  ")
            }
            Divider {}
            BarButton {
                icon.name: "minus.magnifyingglass"
                toolTip: qsTr("Smaller")
                onClicked: root.zoomBy(-1)
            }
            Label {
                Layout.preferredWidth: 46
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("%1%").arg(Math.round(root.shownZoom * 100))
                font.features: {
                    "tnum": 1
                }

                TapHandler {
                    onTapped: root.zoomBy(0)
                }
            }
            BarButton {
                icon.name: "plus.magnifyingglass"
                toolTip: qsTr("Bigger")
                onClicked: root.zoomBy(1)
            }
            BarButton {
                icon.name: "arrow.up.left.and.down.right.magnifyingglass"
                toolTip: qsTr("Fit")
                checkable: true
                checked: root.fitting
                onClicked: root.fit()
            }
        }
    }

    Flickable {
        id: flick

        anchors.top: bar.bottom
        anchors.left: parent.left
        anchors.right: adjust.visible ? adjust.left : parent.right
        anchors.bottom: parent.bottom
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        // Dragging in the image belongs to the tool in use.
        interactive: root.tool !== "markup" && root.tool !== "redact"
        contentWidth: Math.max(width, root.imageSize.width * root.shownZoom + 2 * root.margin)
        contentHeight: Math.max(height, root.imageSize.height * root.shownZoom + 2 * root.margin)
        visible: imageEditor.status === ImageEditor.Ready
        ScrollBar.vertical: OverlayScrollBar {}
        ScrollBar.horizontal: OverlayScrollBar {}

        // The image on screen: its checkerboard, then the image at its pixel size scaled to the zoom.
        Item {
            id: stage

            x: Math.max(root.margin, (flick.width - width) / 2)
            y: Math.max(root.margin, (flick.height - height) / 2)
            width: root.imageSize.width * root.shownZoom
            height: root.imageSize.height * root.shownZoom

            Image {
                anchors.fill: parent
                source: "checker.svg"
                sourceSize: Qt.size(16, 16)
                fillMode: Image.Tile
                opacity: 0.6
            }

            // In the image's pixels.
            Item {
                id: pixels

                width: root.imageSize.width
                height: root.imageSize.height
                scale: root.shownZoom
                transformOrigin: Item.TopLeft

                Item {
                    anchors.fill: parent
                    // Straightening: turned as it will be.
                    rotation: root.tool === "straighten" ? root.angle : 0

                    ImageCanvas {
                        id: canvas

                        anchors.fill: parent
                        editor: imageEditor
                        pixelated: root.shownZoom >= 3
                        visible: !effect.visible
                    }
                    MultiEffect {
                        id: effect

                        anchors.fill: parent
                        source: canvas
                        visible: root.tool === "adjust" && adjust.changed
                        autoPaddingEnabled: false
                        brightness: adjust.brightness
                        contrast: adjust.contrast
                        saturation: adjust.saturation
                        blurEnabled: adjust.blur > 0
                        blur: adjust.blur
                        blurMax: 64
                        colorization: adjust.colorization
                        colorizationColor: adjust.tint
                    }
                }

                MarkupLayer {
                    id: markup

                    anchors.fill: parent
                    visible: root.tool === "markup"
                    enabled: visible
                }

                // Hiding a part: the rectangle dragged.
                Item {
                    anchors.fill: parent
                    visible: root.tool === "redact"
                    enabled: visible

                    Rectangle {
                        id: redaction

                        visible: redactDrag.active
                        color: Qt.alpha(SystemColors.controlAccent, 0.2)
                        border.color: SystemColors.controlAccent
                        border.width: 1 / root.shownZoom
                    }
                    DragHandler {
                        id: redactDrag

                        target: null
                        cursorShape: Qt.CrossCursor
                        onCentroidChanged: {
                            if (!active)
                                return;
                            const from = centroid.pressPosition, to = centroid.position;
                            redaction.x = Math.min(from.x, to.x);
                            redaction.y = Math.min(from.y, to.y);
                            redaction.width = Math.abs(to.x - from.x);
                            redaction.height = Math.abs(to.y - from.y);
                        }
                        onActiveChanged: {
                            if (!active && redaction.width >= 2 && redaction.height >= 2)
                                imageEditor.redact(Qt.rect(Math.round(redaction.x), Math.round(redaction.y), Math.round(redaction.width), Math.round(redaction.height)), root.pixelate);
                            if (!active)
                                redaction.width = 0;
                        }
                    }
                }

                // The eyedropper: what the pointer is on; a click copies it.
                Item {
                    anchors.fill: parent
                    visible: root.tool === "pick"
                    enabled: visible

                    HoverHandler {
                        cursorShape: Qt.CrossCursor
                        onPointChanged: root.hovered = hovered ? imageEditor.colorAt(Qt.point(Math.floor(point.position.x), Math.floor(point.position.y))) : "transparent"
                    }
                    TapHandler {
                        onTapped: eventPoint => {
                            const color = imageEditor.colorAt(Qt.point(Math.floor(eventPoint.position.x), Math.floor(eventPoint.position.y)));
                            if (!color.valid)
                                return;
                            const text = color.a < 1 ? color.toString() : color.toString().slice(0, 7);
                            imageEditor.copyText(text.toUpperCase());
                            root.picked = color;
                            root.notify(qsTr("Copied %1.").arg(text.toUpperCase()));
                        }
                    }
                }
            }

            // Straightening: the part kept, with a grid to level against.
            Rectangle {
                readonly property rect area: root.tool === "straighten" ? imageEditor.straightenedArea(root.angle) : Qt.rect(0, 0, 0, 0)

                visible: root.tool === "straighten"
                x: area.x * root.shownZoom
                y: area.y * root.shownZoom
                width: area.width * root.shownZoom
                height: area.height * root.shownZoom
                color: "transparent"
                border.color: "white"
                border.width: 1

                Repeater {
                    model: 8

                    delegate: Rectangle {
                        required property int index
                        readonly property bool vertical: index < 4

                        x: vertical ? parent.width * (index + 1) / 5 : 0
                        y: vertical ? 0 : parent.height * (index - 3) / 5
                        width: vertical ? 1 : parent.width
                        height: vertical ? parent.height : 1
                        color: Qt.rgba(1, 1, 1, 0.3)
                    }
                }
            }

            CropOverlay {
                id: crop

                anchors.fill: parent
                visible: root.tool === "crop"
                imageSize: root.imageSize
                zoom: root.shownZoom
                ratio: cropRatio.ratios[cropRatio.currentIndex]
            }
        }

        // Zoom: ⌘ or ⌥ with the wheel, a pinch; a double click between fitting and 1:1.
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
        TapHandler {
            enabled: root.tool === "" || root.tool === "adjust"
            onDoubleTapped: eventPoint => {
                if (root.fitting && root.fitZoom < 1)
                    root.zoomAt(1, eventPoint.position);
                else
                    root.fit();
            }
        }
    }

    AdjustPanel {
        id: adjust

        anchors.top: bar.bottom
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: 240
        visible: root.tool === "adjust"
        onApplyRequested: root.applyAdjustments()
        onCloseRequested: root.use("")
        onInvertRequested: imageEditor.invert()
        onSharpenRequested: imageEditor.sharpen(0.5)
    }

    BusyIndicator {
        anchors.centerIn: flick
        running: imageEditor.status === ImageEditor.Loading || imageEditor.saving
        visible: running
    }
    Label {
        anchors.centerIn: flick
        width: Math.min(implicitWidth, flick.width - 48)
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
        visible: imageEditor.status === ImageEditor.Failed
        text: qsTr("“%1” cannot be shown: %2").arg(imageEditor.url.toString().split("/").pop()).arg(imageEditor.error)
        color: SystemColors.secondaryLabel
    }
    // What a tool tells (a color copied, an export).
    Rectangle {
        anchors.horizontalCenter: flick.horizontalCenter
        anchors.bottom: flick.bottom
        anchors.bottomMargin: 14
        width: notice.implicitWidth + 24
        height: notice.implicitHeight + 10
        radius: height / 2
        color: Appearance.dark ? Qt.rgba(0.17, 0.17, 0.17, 0.92) : Qt.rgba(0.96, 0.96, 0.96, 0.92)
        border.color: Qt.alpha(SystemColors.label, 0.12)
        visible: notice.text !== ""

        Label {
            id: notice

            anchors.centerIn: parent
            color: SystemColors.label
        }
        Timer {
            running: notice.text !== ""
            interval: 3000
            onTriggered: notice.text = ""
        }
    }

    Menu {
        id: metadataMenu

        popupType: Popup.Native

        MenuItem {
            text: qsTr("Remove Metadata from the File")
            enabled: imageEditor.writable
            onTriggered: imageEditor.save()
        }
    }
    ExportPopup {
        id: exportPopup

        x: Math.min(exportButton.mapToItem(root, 0, 0).x, root.width - width - 8)
        y: bar.height + 4
        editor: imageEditor
    }
    CanvasPopup {
        id: canvasPopup

        x: canvasButton.mapToItem(root, 0, 0).x
        y: bar.height + 4
        editor: imageEditor
        picked: root.picked
    }

    Popup {
        id: resizePopup

        property bool keepRatio: true

        x: resizeButton.mapToItem(root, 0, 0).x
        y: bar.height + 4
        padding: 14
        focus: true
        onOpened: {
            widthBox.value = root.imageSize.width;
            heightBox.value = root.imageSize.height;
        }

        ColumnLayout {
            spacing: 10

            Label {
                text: qsTr("Resize")
                font.bold: true
            }
            GridLayout {
                columns: 3
                columnSpacing: 8
                rowSpacing: 6

                Label {
                    text: qsTr("Width")
                }
                SpinBox {
                    id: widthBox

                    from: 1
                    to: 32768
                    editable: true
                    onValueModified: {
                        if (resizePopup.keepRatio && root.imageSize.width > 0)
                            heightBox.value = Math.max(1, Math.round(value * root.imageSize.height / root.imageSize.width));
                    }
                }
                Label {
                    text: qsTr("px")
                    color: SystemColors.secondaryLabel
                }
                Label {
                    text: qsTr("Height")
                }
                SpinBox {
                    id: heightBox

                    from: 1
                    to: 32768
                    editable: true
                    onValueModified: {
                        if (resizePopup.keepRatio && root.imageSize.height > 0)
                            widthBox.value = Math.max(1, Math.round(value * root.imageSize.width / root.imageSize.height));
                    }
                }
                Label {
                    text: qsTr("px")
                    color: SystemColors.secondaryLabel
                }
            }
            CheckBox {
                text: qsTr("Keep proportions")
                checked: resizePopup.keepRatio
                onToggled: resizePopup.keepRatio = checked
            }
            RowLayout {
                spacing: 6

                Repeater {
                    model: [25, 50, 200]

                    delegate: Button {
                        required property int modelData

                        text: qsTr("%1%").arg(modelData)
                        focusPolicy: Qt.NoFocus
                        onClicked: {
                            widthBox.value = Math.max(1, Math.round(root.imageSize.width * modelData / 100));
                            heightBox.value = Math.max(1, Math.round(root.imageSize.height * modelData / 100));
                        }
                    }
                }
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: 6

                Button {
                    text: qsTr("Cancel")
                    onClicked: resizePopup.close()
                }
                Button {
                    text: qsTr("Resize")
                    highlighted: true
                    onClicked: {
                        imageEditor.resize(Qt.size(widthBox.value, heightBox.value));
                        resizePopup.close();
                    }
                }
            }
        }
    }

}
