pragma ComponentBehavior: Bound

import QtQuick

// The crop rectangle over the image shown at `zoom` (its parent: the image
// on screen): the rest dimmed, dragged by its body and its corners and edges,
// held to `ratio` (width / height; 0: free) and to the image.
Item {
    id: overlay

    required property size imageSize
    required property real zoom
    property real ratio: 0
    // In the image's pixels.
    property rect area: Qt.rect(0, 0, imageSize.width, imageSize.height)

    readonly property rect shown: Qt.rect(area.x * zoom, area.y * zoom, area.width * zoom, area.height * zoom)

    // The whole image, or the largest centered part of `ratio`.
    function reset() {
        const w = imageSize.width;
        const h = imageSize.height;
        if (ratio <= 0) {
            area = Qt.rect(0, 0, w, h);
            return;
        }
        const width = Math.min(w, h * ratio);
        const height = width / ratio;
        area = Qt.rect(Math.round((w - width) / 2), Math.round((h - height) / 2), Math.round(width), Math.round(height));
    }

    // `edges` of the area moved by (dx, dy) image pixels: "l", "t", "r", "b", or all to move it.
    function drag(start: rect, edges: string, dx: real, dy: real) {
        const w = imageSize.width;
        const h = imageSize.height;
        if (edges === "move") {
            area = Qt.rect(Math.max(0, Math.min(w - start.width, start.x + dx)), Math.max(0, Math.min(h - start.height, start.y + dy)), start.width, start.height);
            return;
        }
        let left = start.x;
        let top = start.y;
        let right = start.x + start.width;
        let bottom = start.y + start.height;
        if (edges.includes("l"))
            left = Math.max(0, Math.min(right - 1, left + dx));
        if (edges.includes("r"))
            right = Math.min(w, Math.max(left + 1, right + dx));
        if (edges.includes("t"))
            top = Math.max(0, Math.min(bottom - 1, top + dy));
        if (edges.includes("b"))
            bottom = Math.min(h, Math.max(top + 1, bottom + dy));
        if (ratio > 0) {
            // The edge dragged leads; the other side follows, within the image.
            const horizontal = edges.includes("l") || edges.includes("r");
            if (horizontal) {
                const height = Math.min((right - left) / ratio, edges.includes("t") ? bottom : h - top);
                if (edges.includes("t"))
                    top = bottom - height;
                else
                    bottom = top + height;
                if (edges.includes("l"))
                    left = right - height * ratio;
                else
                    right = left + height * ratio;
            } else {
                const width = Math.min((bottom - top) * ratio, w - left);
                right = left + width;
                if (edges.includes("t"))
                    top = bottom - width / ratio;
                else
                    bottom = top + width / ratio;
            }
        }
        area = Qt.rect(Math.round(left), Math.round(top), Math.round(right - left), Math.round(bottom - top));
    }

    onRatioChanged: reset()

    // The rest of the image, dimmed.
    Repeater {
        model: [Qt.rect(0, 0, overlay.width, overlay.shown.y), Qt.rect(0, overlay.shown.y + overlay.shown.height, overlay.width, overlay.height - overlay.shown.y - overlay.shown.height), Qt.rect(0, overlay.shown.y, overlay.shown.x, overlay.shown.height), Qt.rect(overlay.shown.x + overlay.shown.width, overlay.shown.y, overlay.width - overlay.shown.x - overlay.shown.width, overlay.shown.height)]

        delegate: Rectangle {
            required property rect modelData

            x: modelData.x
            y: modelData.y
            width: Math.max(0, modelData.width)
            height: Math.max(0, modelData.height)
            color: Qt.rgba(0, 0, 0, 0.5)
        }
    }

    Rectangle {
        id: frame

        x: overlay.shown.x
        y: overlay.shown.y
        width: overlay.shown.width
        height: overlay.shown.height
        color: "transparent"
        border.color: "white"
        border.width: 1

        // Thirds, as a camera's grid.
        Repeater {
            model: 4

            delegate: Rectangle {
                required property int index
                readonly property bool vertical: index < 2

                x: vertical ? frame.width * (index + 1) / 3 : 0
                y: vertical ? 0 : frame.height * (index - 1) / 3
                width: vertical ? 1 : frame.width
                height: vertical ? frame.height : 1
                color: Qt.rgba(1, 1, 1, 0.35)
            }
        }

        DragHandler {
            id: mover

            property rect start

            target: null
            cursorShape: Qt.SizeAllCursor
            onActiveChanged: start = overlay.area
            onTranslationChanged: {
                if (active)
                    overlay.drag(start, "move", translation.x / overlay.zoom, translation.y / overlay.zoom);
            }
        }
    }

    // Corners and edges: each drags those edges.
    Repeater {
        model: ["lt", "t", "rt", "r", "rb", "b", "lb", "l"]

        delegate: Rectangle {
            id: handle

            required property string modelData
            readonly property bool corner: modelData.length === 2

            x: (modelData.includes("l") ? frame.x : modelData.includes("r") ? frame.x + frame.width : frame.x + frame.width / 2) - width / 2
            y: (modelData.includes("t") ? frame.y : modelData.includes("b") ? frame.y + frame.height : frame.y + frame.height / 2) - height / 2
            width: corner ? 14 : (modelData === "t" || modelData === "b" ? 22 : 6)
            height: corner ? 14 : (modelData === "l" || modelData === "r" ? 22 : 6)
            radius: 3
            color: "white"
            border.color: Qt.rgba(0, 0, 0, 0.4)

            DragHandler {
                property rect start

                target: null
                margin: 6
                cursorShape: handle.corner ? (handle.modelData === "lt" || handle.modelData === "rb" ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor) : (handle.modelData === "l" || handle.modelData === "r" ? Qt.SizeHorCursor : Qt.SizeVerCursor)
                onActiveChanged: start = overlay.area
                onTranslationChanged: {
                    if (active)
                        overlay.drag(start, handle.modelData, translation.x / overlay.zoom, translation.y / overlay.zoom);
                }
            }
        }
    }

    Rectangle {
        anchors.horizontalCenter: frame.horizontalCenter
        anchors.top: frame.bottom
        anchors.topMargin: 8
        width: sizeLabel.implicitWidth + 12
        height: sizeLabel.implicitHeight + 4
        radius: height / 2
        color: Qt.rgba(0, 0, 0, 0.6)
        visible: mover.active || overlay.area.width !== overlay.imageSize.width || overlay.area.height !== overlay.imageSize.height

        Text {
            id: sizeLabel

            anchors.centerIn: parent
            text: qsTr("%1 × %2").arg(overlay.area.width).arg(overlay.area.height)
            color: "white"
            font.pixelSize: 11
        }
    }
}
