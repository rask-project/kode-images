pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import Kode.Sdk
import Rask.Controls
import Rask.Platform

// An SVG's preview in its split (its text a toggle away: View > Show
// Source), redrawn as it is edited, sharp at any zoom. A click chooses an
// element (Escape: the group around it); the inspector changes its fill and
// stroke, a color everywhere it is used, and hides groups while looking.
// Each change is an edit of the text: Kode's Undo, Save.
FocusScope {
    id: root

    // Kode's: the document (`viewer.document`) and View's zoom.
    property ViewerRef viewer
    property bool fitting: true
    property real zoom: 1
    property bool inspecting: true

    readonly property real margin: 24
    readonly property size imageSize: Qt.size(Math.max(1, preview.imageSize.width), Math.max(1, preview.imageSize.height))
    readonly property real fitZoom: Math.min((flick.width - 2 * margin) / imageSize.width, (flick.height - 2 * margin) / imageSize.height)
    readonly property real shownZoom: fitting ? Math.max(fitZoom, 0.01) : zoom
    readonly property list<real> steps: [0.05, 0.1, 0.25, 0.33, 0.5, 0.67, 0.75, 1, 1.5, 2, 3, 4, 6, 8, 12, 16, 24, 32, 64]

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

    function fit() {
        fitting = true;
        flick.contentX = 0;
        flick.contentY = 0;
    }

    // A color for the element chosen (`property`), or in place of `from` everywhere.
    function pickColor(property: string, from: color) {
        colorDialog.property = property;
        colorDialog.from = from;
        colorDialog.selectedColor = from;
        colorDialog.open();
    }

    focus: true
    Keys.onEscapePressed: preview.selectParent()

    Connections {
        target: root.viewer

        function onZoomRequested(step: int) {
            root.zoomBy(step);
        }
    }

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
            anchors.leftMargin: 12
            anchors.rightMargin: 8
            spacing: 2

            Label {
                Layout.fillWidth: true
                elide: Text.ElideRight
                color: preview.selected >= 0 ? SystemColors.label : SystemColors.secondaryLabel
                text: preview.selected >= 0 ? preview.selectedName : qsTr("Click an element to choose it")
            }
            Label {
                Layout.rightMargin: 6
                color: SystemColors.secondaryLabel
                font.features: {
                    "tnum": 1
                }
                text: preview.ready ? qsTr("%1 × %2  ·  SVG").arg(Math.round(preview.imageSize.width)).arg(Math.round(preview.imageSize.height)) : ""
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
            BarSeparator {
                Layout.leftMargin: 4
                Layout.rightMargin: 4
            }
            BarButton {
                id: exportButton

                icon.name: "square.and.arrow.up"
                toolTip: qsTr("Export as PNG…")
                onClicked: exportMenu.popup(exportButton, 0, exportButton.height)
            }
            BarButton {
                icon.name: "sidebar.right"
                toolTip: root.inspecting ? qsTr("Hide Inspector") : qsTr("Show Inspector")
                checkable: true
                checked: root.inspecting
                onClicked: root.inspecting = !root.inspecting
            }
        }
    }

    Flickable {
        id: flick

        anchors.top: bar.bottom
        anchors.left: parent.left
        anchors.right: inspector.visible ? inspector.left : parent.right
        anchors.bottom: parent.bottom
        clip: true
        boundsBehavior: Flickable.StopAtBounds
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
            visible: preview.ready

            Image {
                anchors.fill: parent
                source: "checker.svg"
                sourceSize: Qt.size(16, 16)
                fillMode: Image.Tile
                opacity: 0.6
            }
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
        TapHandler {
            onTapped: eventPoint => {
                root.forceActiveFocus();
                const x = (flick.contentX + eventPoint.position.x - stage.x) / root.shownZoom;
                const y = (flick.contentY + eventPoint.position.y - stage.y) / root.shownZoom;
                preview.selected = preview.elementAt(Qt.point(x, y));
            }
            onDoubleTapped: eventPoint => {
                if (preview.selected < 0)
                    root.fitting ? root.zoomAt(Math.max(1, root.fitZoom * 2), eventPoint.position) : root.fit();
            }
        }
    }

    // Drawn over the part in view only: sharp at any zoom without a texture the image's size.
    SvgPreview {
        id: preview

        anchors.fill: flick
        document: root.viewer ? root.viewer.document : null
        zoom: root.shownZoom
        origin: Qt.point(stage.x - flick.contentX, stage.y - flick.contentY)
    }

    // The element chosen, outlined.
    Rectangle {
        readonly property rect area: preview.selectedArea

        x: flick.x + preview.origin.x + area.x * root.shownZoom - 1
        y: flick.y + preview.origin.y + area.y * root.shownZoom - 1
        width: area.width * root.shownZoom + 2
        height: area.height * root.shownZoom + 2
        visible: preview.selected >= 0 && area.width >= 0
        color: "transparent"
        border.color: SystemColors.controlAccent
        border.width: 1.5
    }

    Label {
        anchors.centerIn: flick
        width: Math.min(implicitWidth, flick.width - 48)
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
        visible: !preview.ready && root.viewer !== null && root.viewer.document !== null && !root.viewer.document.loading
        text: preview.error !== "" ? qsTr("This SVG cannot be drawn: %1").arg(preview.error) : qsTr("This SVG cannot be drawn.")
        color: SystemColors.secondaryLabel
    }
    // Being typed: the last version that could be drawn stays.
    Rectangle {
        anchors.horizontalCenter: flick.horizontalCenter
        anchors.bottom: flick.bottom
        anchors.bottomMargin: 12
        width: Math.min(flick.width - 24, problem.implicitWidth + 20)
        height: problem.implicitHeight + 8
        radius: height / 2
        color: Appearance.dark ? Qt.rgba(0.17, 0.17, 0.17, 0.92) : Qt.rgba(0.96, 0.96, 0.96, 0.92)
        border.color: Qt.alpha(SystemColors.label, 0.12)
        visible: preview.ready && preview.error !== ""

        Label {
            id: problem

            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width - 20)
            elide: Text.ElideRight
            text: qsTr("Not well-formed (%1): the last version drawn shows.").arg(preview.error)
            color: SystemColors.secondaryLabel
        }
    }
    Label {
        id: exportError

        anchors.horizontalCenter: flick.horizontalCenter
        anchors.top: flick.top
        anchors.topMargin: 12
        visible: text !== ""
        color: SystemColors.secondaryLabel

        Timer {
            running: exportError.text !== ""
            interval: 6000
            onTriggered: exportError.text = ""
        }
    }

    SvgInspector {
        id: inspector

        anchors.top: bar.bottom
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: 250
        visible: root.inspecting && preview.ready
        svg: preview
        onColorRequested: (property, from) => root.pickColor(property, from)
    }

    ColorDialog {
        id: colorDialog

        // "fill", "stroke" or "" (`from` everywhere).
        property string property
        property color from

        title: property === "" ? qsTr("Replace Color") : property === "fill" ? qsTr("Fill") : qsTr("Stroke")
        onAccepted: {
            if (property === "")
                preview.replaceColor(from, selectedColor);
            else
                preview.setColor(property, selectedColor);
        }
    }

    Menu {
        id: exportMenu

        popupType: Popup.Native

        Repeater {
            model: [1, 2, 3]

            delegate: MenuItem {
                required property int modelData

                text: qsTr("PNG at %1× (%2 × %3)…").arg(modelData).arg(Math.round(preview.imageSize.width * modelData)).arg(Math.round(preview.imageSize.height * modelData))
                onTriggered: {
                    exportDialog.scale = modelData;
                    exportDialog.open();
                }
            }
        }
    }
    FileDialog {
        id: exportDialog

        property int scale: 1

        title: qsTr("Export as PNG")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "png"
        nameFilters: [qsTr("PNG (*.png)")]
        onAccepted: preview.exportPng(selectedFile, scale)
    }
    Connections {
        target: preview

        function onExported(error: string) {
            exportError.text = error;
        }
    }
}
