pragma ComponentBehavior: Bound

import QtQuick

import Rask.Platform

// A ruler along the preview, in the image's units: a tick every round step
// at least 50 pixels apart, numbered, and the pointer's place marked.
Rectangle {
    id: ruler

    required property bool horizontal
    // Where the image's corner is along the ruler, and pixels a unit of the image.
    required property real offset
    required property real zoom
    // The viewBox's units a pixel of the image, and its start.
    required property real unitsPerPixel
    required property real start
    // The pointer, in the image (negative: away).
    property real mark: -1

    readonly property real length: horizontal ? width : height
    readonly property real pixelsPerUnit: zoom / unitsPerPixel
    // 1, 2 or 5 times a power of ten.
    readonly property real step: {
        const wanted = 50 / pixelsPerUnit;
        const power = Math.pow(10, Math.floor(Math.log10(wanted)));
        return [1, 2, 5, 10].map(f => f * power).find(s => s >= wanted);
    }
    readonly property real first: Math.floor((start + (-offset / pixelsPerUnit)) / step) * step

    color: Qt.alpha(SystemColors.label, 0.04)
    clip: true

    Rectangle {
        x: ruler.horizontal ? 0 : parent.width - 1
        y: ruler.horizontal ? parent.height - 1 : 0
        width: ruler.horizontal ? parent.width : 1
        height: ruler.horizontal ? 1 : parent.height
        color: Qt.alpha(SystemColors.label, 0.12)
    }
    Repeater {
        model: ruler.visible ? Math.ceil(ruler.length / (ruler.step * ruler.pixelsPerUnit)) + 2 : 0

        Item {
            id: tick

            required property int index
            readonly property real value: ruler.first + index * ruler.step
            readonly property real at: ruler.offset + (value - ruler.start) * ruler.pixelsPerUnit

            x: ruler.horizontal ? at : 0
            y: ruler.horizontal ? 0 : at

            Rectangle {
                x: ruler.horizontal ? 0 : ruler.width - 6
                y: ruler.horizontal ? ruler.height - 6 : 0
                width: ruler.horizontal ? 1 : 6
                height: ruler.horizontal ? 6 : 1
                color: SystemColors.tertiaryLabel
            }
            Text {
                x: ruler.horizontal ? 3 : 1
                y: ruler.horizontal ? 1 : 2
                text: Math.round(tick.value * 1000) / 1000
                font.pixelSize: 9
                color: SystemColors.secondaryLabel
                rotation: ruler.horizontal ? 0 : -90
                transformOrigin: Item.TopLeft
                transform: Translate {
                    y: ruler.horizontal ? 0 : 14
                }
            }
        }
    }
    Rectangle {
        readonly property real at: ruler.offset + ruler.mark * ruler.zoom

        visible: ruler.mark >= 0
        x: ruler.horizontal ? at : 0
        y: ruler.horizontal ? 0 : at
        width: ruler.horizontal ? 1 : ruler.width
        height: ruler.horizontal ? ruler.height : 1
        color: SystemColors.controlAccent
    }
}
