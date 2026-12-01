pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Shapes

// Marks over the image, in its pixels (its parent is the image at 1:1,
// scaled): drawn by dragging (a text placed by a click), kept here until
// applied (`marks`, as ImageEditor.annotate() takes them), the last taken
// back by Kode's Undo.
Item {
    id: markupLayer

    // "arrow", "box", "ellipse", "highlight" or "text".
    property string kind: "arrow"
    property color color: "#ff3b30"
    // A line's width; a text's height is six times it.
    property real size: 4
    property var marks: []
    // The one being dragged; null: none.
    property var drawing: null

    function undo() {
        marks = marks.slice(0, -1);
    }

    function clear() {
        marks = [];
        drawing = null;
        textField.visible = false;
    }

    function add(mark: var) {
        marks = [...marks, mark];
    }

    // A text being typed is placed as it stands.
    function commitText() {
        if (textField.visible && textField.text.trim() !== "")
            add({
                kind: "text",
                from: Qt.point(textField.x, textField.y),
                to: Qt.point(textField.x, textField.y),
                color: color,
                size: size * 6,
                text: textField.text
            });
        textField.visible = false;
        textField.text = "";
    }

    component MarkView: Item {
        id: view

        required property var mark
        readonly property real startX: Math.min(mark.from.x, mark.to.x)
        readonly property real startY: Math.min(mark.from.y, mark.to.y)
        readonly property real w: Math.abs(mark.to.x - mark.from.x)
        readonly property real h: Math.abs(mark.to.y - mark.from.y)

        // Arrows and ellipses: as ImageTools draws them.
        Shape {
            visible: view.mark.kind === "arrow" || view.mark.kind === "ellipse"
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: view.mark.color
                strokeWidth: view.mark.size
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin

                PathSvg {
                    path: {
                        const m = view.mark;
                        if (m.kind === "ellipse") {
                            const rx = view.w / 2, ry = view.h / 2, cx = view.startX + rx, cy = view.startY + ry;
                            return `M ${cx - rx} ${cy} A ${rx} ${ry} 0 1 0 ${cx + rx} ${cy} A ${rx} ${ry} 0 1 0 ${cx - rx} ${cy}`;
                        }
                        const head = Math.max(m.size * 4, 12);
                        const length = Math.hypot(m.to.x - m.from.x, m.to.y - m.from.y);
                        if (length <= head)
                            return `M ${m.from.x} ${m.from.y} L ${m.to.x} ${m.to.y}`;
                        const shaft = (length - head * 0.6) / length;
                        return `M ${m.from.x} ${m.from.y} L ${m.from.x + (m.to.x - m.from.x) * shaft} ${m.from.y + (m.to.y - m.from.y) * shaft}`;
                    }
                }
            }
            ShapePath {
                strokeColor: "transparent"
                fillColor: view.mark.kind === "arrow" ? view.mark.color : "transparent"

                PathSvg {
                    path: {
                        const m = view.mark;
                        const head = Math.max(m.size * 4, 12);
                        if (m.kind !== "arrow" || Math.hypot(m.to.x - m.from.x, m.to.y - m.from.y) <= head)
                            return "";
                        const angle = Math.atan2(m.to.y - m.from.y, m.to.x - m.from.x);
                        const spread = Math.PI / 7;
                        return `M ${m.to.x} ${m.to.y} L ${m.to.x - Math.cos(angle - spread) * head} ${m.to.y - Math.sin(angle - spread) * head} L ${m.to.x - Math.cos(angle + spread) * head} ${m.to.y - Math.sin(angle + spread) * head} Z`;
                    }
                }
            }
        }
        Rectangle {
            visible: view.mark.kind === "box" || view.mark.kind === "highlight"
            x: view.startX
            y: view.startY
            width: view.w
            height: view.h
            color: view.mark.kind === "highlight" ? Qt.alpha(view.mark.color, 0.45) : "transparent"
            border.color: view.mark.color
            border.width: view.mark.kind === "box" ? view.mark.size : 0
        }
        Text {
            visible: view.mark.kind === "text"
            x: view.mark.from.x
            y: view.mark.from.y
            text: view.mark.text ?? ""
            color: view.mark.color
            font.pixelSize: Math.max(4, view.mark.size)
            font.bold: true
        }
    }

    Repeater {
        model: markupLayer.marks

        delegate: MarkView {
            required property var modelData

            anchors.fill: parent
            mark: modelData
        }
    }
    MarkView {
        anchors.fill: parent
        visible: markupLayer.drawing !== null
        mark: markupLayer.drawing ?? {
            kind: "",
            from: Qt.point(0, 0),
            to: Qt.point(0, 0),
            color: "transparent",
            size: 0
        }
    }

    DragHandler {
        target: null
        enabled: markupLayer.kind !== "text"
        cursorShape: Qt.CrossCursor
        onActiveChanged: {
            if (active) {
                markupLayer.drawing = {
                    kind: markupLayer.kind,
                    from: centroid.pressPosition,
                    to: centroid.pressPosition,
                    color: markupLayer.color,
                    size: markupLayer.size
                };
                return;
            }
            if (markupLayer.drawing && Math.hypot(markupLayer.drawing.to.x - markupLayer.drawing.from.x, markupLayer.drawing.to.y - markupLayer.drawing.from.y) > 2)
                markupLayer.add(markupLayer.drawing);
            markupLayer.drawing = null;
        }
        onCentroidChanged: {
            if (active && markupLayer.drawing)
                markupLayer.drawing = Object.assign({}, markupLayer.drawing, {
                    to: centroid.position
                });
        }
    }
    TapHandler {
        enabled: markupLayer.kind === "text"
        cursorShape: Qt.IBeamCursor
        onTapped: eventPoint => {
            markupLayer.commitText();
            textField.x = eventPoint.position.x;
            textField.y = eventPoint.position.y;
            textField.visible = true;
            textField.forceActiveFocus();
        }
    }

    // A text as it is typed, at its size in the image.
    TextField {
        id: textField

        visible: false
        padding: 0
        background: null
        color: markupLayer.color
        font.pixelSize: Math.max(4, markupLayer.size * 6)
        font.bold: true
        placeholderText: qsTr("Text")
        onAccepted: markupLayer.commitText()
        Keys.onEscapePressed: {
            visible = false;
            text = "";
        }
    }
}
