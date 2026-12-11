pragma ComponentBehavior: Bound

import QtQuick

import Rask.Platform

// Over an SVG's preview, in its coordinates (`origin` where the image's
// corner is, `zoom` pixels a unit of the image): the pixel grid, the shape
// under the pointer, the elements chosen and the handles that resize and
// turn them, a path's points, a rectangle being drawn, snapping's guides
// and the distances measured.
Item {
    id: overlay

    required property SvgModel svg
    required property real zoom
    required property point origin
    // Shown and used: the grid past 800%, the handles while choosing.
    property bool grid: false
    property bool snapToGrid: false
    property bool handles: true
    // A rectangle being drawn or swept, in the image (empty: none), and what draws it: "choose", "rect", "ellipse",
    // "line".
    property rect sweep: Qt.rect(0, 0, 0, 0)
    property string sweepKind: ""
    // Snapping's guides while moving: x and y lines in the image.
    property var guidesX: []
    property var guidesY: []
    // The element measured to (⌥ held), -1: none.
    property int measured: -1

    readonly property bool gridShown: grid && zoom >= 8
    readonly property color accent: SystemColors.controlAccent

    // A point of the image in the overlay.
    function view(x: real, y: real): point {
        return Qt.point(origin.x + x * zoom, origin.y + y * zoom);
    }
    function viewRect(area: rect): rect {
        return Qt.rect(origin.x + area.x * zoom, origin.y + area.y * zoom, area.width * zoom, area.height * zoom);
    }
    // A point of the overlay in the image.
    function image(point: point): point {
        return Qt.point((point.x - origin.x) / zoom, (point.y - origin.y) / zoom);
    }

    // An outline over a rectangle of the image.
    component Outline: Rectangle {
        required property rect area
        property real thickness: 1

        readonly property rect shown: overlay.viewRect(area)

        x: shown.x - thickness / 2
        y: shown.y - thickness / 2
        width: shown.width + thickness
        height: shown.height + thickness
        color: "transparent"
        border.width: thickness
        border.color: overlay.accent
    }

    // The pixel grid: a line between each pixel of the image in view.
    Item {
        anchors.fill: parent
        visible: overlay.gridShown
        clip: true

        Repeater {
            model: overlay.gridShown ? Math.ceil(overlay.width / overlay.zoom) + 1 : 0

            Rectangle {
                required property int index

                readonly property real first: Math.ceil(-overlay.origin.x / overlay.zoom)

                x: overlay.origin.x + (first + index) * overlay.zoom
                width: 1
                height: overlay.height
                color: Qt.alpha(SystemColors.label, 0.12)
            }
        }
        Repeater {
            model: overlay.gridShown ? Math.ceil(overlay.height / overlay.zoom) + 1 : 0

            Rectangle {
                required property int index

                readonly property real first: Math.ceil(-overlay.origin.y / overlay.zoom)

                y: overlay.origin.y + (first + index) * overlay.zoom
                width: overlay.width
                height: 1
                color: Qt.alpha(SystemColors.label, 0.12)
            }
        }
    }

    // The shape under the pointer.
    Outline {
        area: overlay.svg.hoveredArea
        visible: overlay.svg.hovered >= 0 && !overlay.svg.selection.includes(overlay.svg.hovered) && area.width >= 0 && overlay.sweepKind === ""
        opacity: 0.6
    }

    // Each element chosen.
    Repeater {
        model: overlay.svg.selectionAreas

        Outline {
            required property rect modelData

            area: modelData
            thickness: overlay.svg.selection.length > 1 ? 1 : 1.5
        }
    }

    // Around them all: the handles.
    Item {
        id: frame

        readonly property rect bounds: overlay.svg.selectionBounds
        readonly property rect shown: overlay.viewRect(bounds)

        anchors.fill: parent
        visible: overlay.handles && overlay.svg.selection.length > 0 && !overlay.svg.editingPath && bounds.width >= 0

        Rectangle {
            x: frame.shown.x
            y: frame.shown.y
            width: frame.shown.width
            height: frame.shown.height
            visible: overlay.svg.selection.length > 1
            color: "transparent"
            border.width: 1
            border.color: overlay.accent
            opacity: 0.5
        }

        // Eight handles: x and y each -1 (left, top), 0 (middle) or 1 (right, bottom).
        Repeater {
            model: [[-1, -1], [0, -1], [1, -1], [1, 0], [1, 1], [0, 1], [-1, 1], [-1, 0]]

            Rectangle {
                id: handle

                required property var modelData
                readonly property int sideX: modelData[0]
                readonly property int sideY: modelData[1]
                // The bounds when the drag began.
                property rect start

                x: frame.shown.x + (sideX + 1) / 2 * frame.shown.width - width / 2
                y: frame.shown.y + (sideY + 1) / 2 * frame.shown.height - height / 2
                width: 8
                height: 8
                radius: 1.5
                color: "white"
                border.width: 1
                border.color: overlay.accent

                HoverHandler {
                    cursorShape: handle.sideX === 0 ? Qt.SizeVerCursor : handle.sideY === 0 ? Qt.SizeHorCursor : handle.sideX === handle.sideY ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
                }
                DragHandler {
                    target: null
                    onActiveChanged: {
                        if (active) {
                            handle.start = frame.bounds;
                            return;
                        }
                        overlay.svg.commitLive();
                    }
                    onTranslationChanged: {
                        const b = handle.start;
                        const fromCenter = (centroid.modifiers & Qt.AltModifier) !== 0;
                        const keep = (centroid.modifiers & Qt.ShiftModifier) !== 0;
                        // The side dragged, where it is now; the anchor: the side across (or the center).
                        let edgeX = b.x + (handle.sideX + 1) / 2 * b.width + translation.x / overlay.zoom;
                        let edgeY = b.y + (handle.sideY + 1) / 2 * b.height + translation.y / overlay.zoom;
                        if (overlay.snapToGrid && overlay.gridShown) {
                            edgeX = Math.round(edgeX);
                            edgeY = Math.round(edgeY);
                        }
                        const anchorX = fromCenter ? b.x + b.width / 2 : b.x + (1 - handle.sideX) / 2 * b.width;
                        const anchorY = fromCenter ? b.y + b.height / 2 : b.y + (1 - handle.sideY) / 2 * b.height;
                        const reachX = (fromCenter ? b.width / 2 : b.width) * handle.sideX;
                        const reachY = (fromCenter ? b.height / 2 : b.height) * handle.sideY;
                        let sx = handle.sideX === 0 || Math.abs(reachX) < 1e-9 ? 1 : (edgeX - anchorX) / reachX;
                        let sy = handle.sideY === 0 || Math.abs(reachY) < 1e-9 ? 1 : (edgeY - anchorY) / reachY;
                        if (keep) {
                            const s = handle.sideX === 0 ? sy : handle.sideY === 0 ? sx : (Math.abs(sx) > Math.abs(sy) ? sx : sy);
                            sx = s;
                            sy = s;
                        }
                        overlay.svg.setLive(Qt.point(0, 0), Qt.point(sx, sy), Qt.point(anchorX, anchorY), 0);
                    }
                }
            }
        }

        // Above the top: turns them about their center.
        Rectangle {
            id: turner

            property real startAngle: 0
            property point center

            x: frame.shown.x + frame.shown.width / 2 - width / 2
            y: frame.shown.y - 26
            width: 10
            height: 10
            radius: 5
            color: "white"
            border.width: 1
            border.color: overlay.accent

            Rectangle {
                anchors.top: parent.bottom
                anchors.horizontalCenter: parent.horizontalCenter
                width: 1
                height: 16
                color: overlay.accent
            }
            HoverHandler {
                cursorShape: Qt.CrossCursor
            }
            DragHandler {
                target: null
                onActiveChanged: {
                    if (active) {
                        const b = frame.bounds;
                        turner.center = Qt.point(b.x + b.width / 2, b.y + b.height / 2);
                        const at = overlay.image(turner.mapToItem(overlay, centroid.pressPosition));
                        turner.startAngle = Math.atan2(at.y - turner.center.y, at.x - turner.center.x);
                        return;
                    }
                    overlay.svg.commitLive();
                }
                onTranslationChanged: {
                    const at = overlay.image(overlay.mapFromItem(null, centroid.scenePosition));
                    let angle = (Math.atan2(at.y - turner.center.y, at.x - turner.center.x) - turner.startAngle) * 180 / Math.PI;
                    if ((centroid.modifiers & Qt.ShiftModifier) !== 0)
                        angle = Math.round(angle / 15) * 15;
                    overlay.svg.setLive(Qt.point(0, 0), Qt.point(1, 1), turner.center, angle);
                }
            }
        }
    }

    // A path's points: anchors square, controls round, each control's line to its anchor.
    Item {
        id: pathEditor

        readonly property var nodes: overlay.svg.pathNodes

        // The anchor a control belongs to: a C's first control the anchor before it, its second the next node.
        function anchorOf(at: int): var {
            const node = nodes[at];
            if (node.index === 0 && at > 0)
                return nodes[at - 1];
            return at + 1 < nodes.length ? nodes[at + 1] : node;
        }

        anchors.fill: parent
        visible: overlay.svg.editingPath

        Repeater {
            model: pathEditor.visible ? pathEditor.nodes.length : 0

            Item {
                id: pathPoint

                required property int index
                readonly property var node: pathEditor.nodes[index]
                readonly property var owner: node.anchor ? node : pathEditor.anchorOf(index)
                readonly property point here: overlay.view(node.x, node.y)
                readonly property point there: overlay.view(owner.x, owner.y)
                readonly property bool chosen: overlay.svg.pathNode === index

                anchors.fill: parent

                // A control's line to its anchor.
                Rectangle {
                    visible: !pathPoint.node.anchor
                    x: pathPoint.here.x
                    y: pathPoint.here.y
                    width: Math.hypot(pathPoint.there.x - pathPoint.here.x, pathPoint.there.y - pathPoint.here.y)
                    height: 1
                    transformOrigin: Item.TopLeft
                    rotation: Math.atan2(pathPoint.there.y - pathPoint.here.y, pathPoint.there.x - pathPoint.here.x) * 180 / Math.PI
                    color: overlay.accent
                    opacity: 0.6
                }
                Rectangle {
                    id: dot

                    x: pathPoint.here.x - width / 2 + drag.activeTranslation.x
                    y: pathPoint.here.y - height / 2 + drag.activeTranslation.y
                    width: pathPoint.node.anchor ? 9 : 7
                    height: width
                    radius: pathPoint.node.anchor ? 1.5 : width / 2
                    color: pathPoint.chosen ? overlay.accent : "white"
                    border.width: 1
                    border.color: overlay.accent

                    DragHandler {
                        id: drag

                        target: null
                        onActiveChanged: {
                            overlay.svg.pathNode = pathPoint.index;
                            if (!active)
                                overlay.svg.movePathNode(pathPoint.index, overlay.image(Qt.point(pathPoint.here.x + translation.x, pathPoint.here.y + translation.y)), true);
                        }
                        onTranslationChanged: {
                            if (active)
                                overlay.svg.movePathNode(pathPoint.index, overlay.image(Qt.point(pathPoint.here.x + translation.x, pathPoint.here.y + translation.y)), false);
                        }
                    }
                    TapHandler {
                        onTapped: overlay.svg.pathNode = pathPoint.index
                    }
                }
            }
        }
    }

    // A rectangle being swept (choosing) or a shape being drawn.
    Item {
        readonly property rect shown: overlay.viewRect(overlay.sweep)

        anchors.fill: parent
        visible: overlay.sweepKind !== ""

        Rectangle {
            x: parent.shown.x
            y: parent.shown.y
            width: parent.shown.width
            height: parent.shown.height
            visible: overlay.sweepKind === "choose" || overlay.sweepKind === "rect" || overlay.sweepKind === "ellipse"
            radius: overlay.sweepKind === "ellipse" ? Math.min(width, height) / 2 : 0
            color: overlay.sweepKind === "choose" ? Qt.alpha(overlay.accent, 0.1) : "transparent"
            border.width: 1
            border.color: overlay.accent
        }
        // A line from the sweep's first corner to its last (width and height may be negative).
        Rectangle {
            visible: overlay.sweepKind === "line"
            x: parent.shown.x
            y: parent.shown.y
            width: Math.hypot(parent.shown.width, parent.shown.height)
            height: 1.5
            transformOrigin: Item.TopLeft
            rotation: Math.atan2(parent.shown.height, parent.shown.width) * 180 / Math.PI
            color: overlay.accent
        }
    }

    // Snapping's guides.
    Repeater {
        model: overlay.guidesX

        Rectangle {
            required property real modelData

            x: overlay.origin.x + modelData * overlay.zoom
            width: 1
            height: overlay.height
            color: "#ff2d55"
        }
    }
    Repeater {
        model: overlay.guidesY

        Rectangle {
            required property real modelData

            y: overlay.origin.y + modelData * overlay.zoom
            width: overlay.width
            height: 1
            color: "#ff2d55"
        }
    }

    // The distances from the selection to the shape under the pointer.
    Repeater {
        model: overlay.measured >= 0 ? overlay.svg.distances(overlay.measured) : []

        Item {
            id: distance

            required property var modelData
            readonly property point from: overlay.view(modelData.x1, modelData.y1)
            readonly property point to: overlay.view(modelData.x2, modelData.y2)

            anchors.fill: parent

            Rectangle {
                x: Math.min(distance.from.x, distance.to.x)
                y: Math.min(distance.from.y, distance.to.y)
                width: Math.max(1, Math.abs(distance.to.x - distance.from.x))
                height: Math.max(1, Math.abs(distance.to.y - distance.from.y))
                color: "#ff2d55"
            }
            Rectangle {
                x: (distance.from.x + distance.to.x) / 2 - width / 2
                y: (distance.from.y + distance.to.y) / 2 - height / 2
                width: length.implicitWidth + 8
                height: length.implicitHeight + 4
                radius: 3
                color: "#ff2d55"

                Text {
                    id: length

                    anchors.centerIn: parent
                    text: Math.round(distance.modelData.length * 100) / 100
                    color: "white"
                    font.pixelSize: 10
                }
            }
        }
    }
}
