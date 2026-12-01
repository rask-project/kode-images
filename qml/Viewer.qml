pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Effects
import QtQuick.Layouts

import Kode.Sdk
import Rask.Controls
import Rask.Platform

// An image in a split, instead of the system's app: fit to the split or
// zoomed (View's Bigger/Smaller/Actual Size, ⌘scroll, a pinch, a double
// click), over a checkerboard where it is transparent; rotated, flipped,
// cropped, resized and adjusted, each one undo step (Kode's Undo), saved
// with Kode's Save or exported to another format.
FocusScope {
    id: root

    // Kode's: the file, and its saving, undo and zoom.
    property ViewerRef viewer
    // "", "crop" or "adjust".
    property string tool: ""
    property bool fitting: true
    property real zoom: 1

    readonly property real margin: 24
    readonly property size imageSize: imageEditor.size
    readonly property real fitZoom: imageSize.width > 0 && imageSize.height > 0 ? Math.min(1, (flick.width - 2 * margin) / imageSize.width, (flick.height - 2 * margin) / imageSize.height) : 1
    readonly property real shownZoom: fitting ? Math.max(fitZoom, 0.01) : zoom
    readonly property list<real> steps: [0.05, 0.1, 0.25, 0.33, 0.5, 0.67, 0.75, 1, 1.5, 2, 3, 4, 6, 8, 12, 16, 24, 32]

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

    function startCrop() {
        tool = "crop";
        cropRatio.currentIndex = 0;
        crop.reset();
    }

    function applyCrop() {
        imageEditor.crop(crop.area);
        tool = "";
    }

    // The adjustments as the effect shows them, at the image's size, into the image.
    function applyAdjustments() {
        effect.grabToImage(result => {
            imageEditor.replace(result.image);
            adjust.reset();
            root.tool = "";
        });
    }

    function sizeText(bytes: real): string {
        if (bytes < 1024)
            return qsTr("%1 bytes").arg(bytes);
        if (bytes < 1024 * 1024)
            return qsTr("%1 KB").arg(Math.round(bytes / 1024));
        return qsTr("%1 MB").arg((bytes / (1024 * 1024)).toFixed(1));
    }

    focus: true
    Keys.onEscapePressed: tool = ""
    Keys.onReturnPressed: {
        if (tool === "crop")
            applyCrop();
    }

    ImageEditor {
        id: imageEditor

        url: root.viewer ? root.viewer.url : ""
        onSaved: error => {
            if (root.viewer)
                root.viewer.saveFinished(error);
        }
        onExported: error => exportError.text = error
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
    Binding {
        target: root.viewer
        property: "canUndo"
        value: imageEditor.canUndo && root.tool === ""
        when: root.viewer !== null
    }
    Binding {
        target: root.viewer
        property: "canRedo"
        value: imageEditor.canRedo && root.tool === ""
        when: root.viewer !== null
    }
    Connections {
        target: root.viewer

        function onSaveRequested() {
            imageEditor.save();
        }
        function onUndoRequested() {
            imageEditor.undo();
        }
        function onRedoRequested() {
            imageEditor.redo();
        }
        function onZoomRequested(step: int) {
            root.zoomBy(step);
        }
    }

    // The tools: what is done to the image, then how it is shown.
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

            // Editing: its buttons give way to the crop's while cropping.
            RowLayout {
                visible: root.tool !== "crop" && imageEditor.status === ImageEditor.Ready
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
                BarSeparator {
                    Layout.leftMargin: 4
                    Layout.rightMargin: 4
                }
                BarButton {
                    icon.name: "crop"
                    toolTip: qsTr("Crop")
                    onClicked: root.startCrop()
                }
                BarButton {
                    id: resizeButton

                    icon.name: "arrow.up.left.and.down.right.and.arrow.up.right.and.down.left"
                    toolTip: qsTr("Resize")
                    onClicked: resizePopup.open()
                }
                BarButton {
                    icon.name: "slider.horizontal.3"
                    toolTip: qsTr("Adjust")
                    checkable: true
                    checked: root.tool === "adjust"
                    onClicked: root.tool = root.tool === "adjust" ? "" : "adjust"
                }
                BarSeparator {
                    Layout.leftMargin: 4
                    Layout.rightMargin: 4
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
                    icon.name: "square.and.arrow.up"
                    toolTip: qsTr("Export…")
                    onClicked: exportDialog.open()
                }
            }

            // Cropping: the shape, then done or not.
            RowLayout {
                visible: root.tool === "crop"
                spacing: 6

                Label {
                    text: qsTr("Crop")
                    font.bold: true
                }
                ComboBox {
                    id: cropRatio

                    readonly property list<real> ratios: [0, root.imageSize.height > 0 ? root.imageSize.width / root.imageSize.height : 1, 1, 4 / 3, 3 / 2, 16 / 9, 3 / 4, 9 / 16]

                    implicitWidth: 130
                    focusPolicy: Qt.NoFocus
                    model: [qsTr("Free"), qsTr("Original"), qsTr("Square"), qsTr("4:3"), qsTr("3:2"), qsTr("16:9"), qsTr("3:4"), qsTr("9:16")]
                }
                Button {
                    focusPolicy: Qt.NoFocus
                    text: qsTr("Cancel")
                    onClicked: root.tool = ""
                }
                Button {
                    focusPolicy: Qt.NoFocus
                    text: qsTr("Crop")
                    highlighted: true
                    onClicked: root.applyCrop()
                }
            }

            Item {
                Layout.fillWidth: true
            }

            Label {
                Layout.rightMargin: 6
                color: SystemColors.secondaryLabel
                font.features: {
                    "tnum": 1
                }
                text: imageEditor.status !== ImageEditor.Ready ? "" : [qsTr("%1 × %2").arg(root.imageSize.width).arg(root.imageSize.height), imageEditor.format, imageEditor.frames > 1 ? qsTr("%1 frames").arg(imageEditor.frames) : "", root.sizeText(imageEditor.fileSize)].filter(part => part !== "").join("  ·  ")
            }
            BarSeparator {
                Layout.leftMargin: 4
                Layout.rightMargin: 4
            }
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

            Item {
                width: root.imageSize.width
                height: root.imageSize.height
                scale: root.shownZoom
                transformOrigin: Item.TopLeft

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
            enabled: root.tool !== "crop"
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
        onCloseRequested: {
            reset();
            root.tool = "";
        }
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
    Label {
        id: exportError

        anchors.horizontalCenter: flick.horizontalCenter
        anchors.bottom: flick.bottom
        anchors.bottomMargin: 12
        visible: text !== ""
        color: SystemColors.secondaryLabel

        Timer {
            running: exportError.text !== ""
            interval: 6000
            onTriggered: exportError.text = ""
        }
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

    FileDialog {
        id: exportDialog

        title: qsTr("Export Image")
        fileMode: FileDialog.SaveFile
        nameFilters: [qsTr("PNG (*.png)"), qsTr("JPEG (*.jpg *.jpeg)"), qsTr("WebP (*.webp)"), qsTr("HEIC (*.heic)"), qsTr("TIFF (*.tif *.tiff)")]
        onAccepted: imageEditor.exportTo(selectedFile)
    }
}
