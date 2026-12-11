pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Rask.Controls
import Rask.Platform

// Beside an SVG's preview: the elements chosen (fill, stroke and their
// details, opacity, place and size, id, label, text, a gradient's stops),
// the colors the file uses (one replaced everywhere), the image at an icon's
// sizes, and its groups and shapes (hidden while looking, dragged to reorder).
Pane {
    id: inspector

    required property SvgModel svg

    readonly property bool chosen: svg.selection.length > 0
    readonly property bool single: svg.selection.length === 1

    // A color for `property` of the elements chosen, or ("") in place of `from` everywhere.
    signal colorRequested(string property, color from)
    // A color for a gradient's stop.
    signal stopColorRequested(var stop)
    // A layer clicked: the keys go back to the drawing.
    signal activated
    // A layer right-clicked (chosen first): the drawing's menu.
    signal contextMenuRequested

    component Heading: Label {
        Layout.topMargin: 8
        font.bold: true
    }

    component Caption: Label {
        Layout.preferredWidth: 58
        color: SystemColors.secondaryLabel
        elide: Text.ElideRight
    }

    // A text written back when editing ends.
    component Field: FilledTextField {
        id: field

        signal committed(string text)

        Layout.fillWidth: true
        clearable: false
        onEditingFinished: committed(text)
    }

    // A property of the elements chosen, as text (empty: taken away).
    component ValueRow: RowLayout {
        id: valueRow

        required property string property
        required property string title
        property string placeholder: ""
        readonly property string value: {
            return inspector.svg.selection.length >= 0 ? inspector.svg.value(property) : "";
        }

        Layout.fillWidth: true
        spacing: 6

        Caption {
            text: valueRow.title
        }
        Field {
            text: valueRow.value
            placeholderText: valueRow.placeholder
            onCommitted: text => {
                if (text !== valueRow.value)
                    inspector.svg.setValue(valueRow.property, text);
            }
        }
    }

    // A keyword property: its choices, "" taking it away.
    component ChoiceRow: RowLayout {
        id: choiceRow

        required property string property
        required property string title
        required property list<string> choices
        readonly property string value: {
            return inspector.svg.selection.length >= 0 ? inspector.svg.value(property) : "";
        }

        Layout.fillWidth: true
        spacing: 6

        Caption {
            text: choiceRow.title
        }
        ComboBox {
            Layout.fillWidth: true
            focusPolicy: Qt.NoFocus
            model: [qsTr("inherited")].concat(choiceRow.choices)
            currentIndex: Math.max(0, choiceRow.choices.indexOf(choiceRow.value) + 1)
            onActivated: index => inspector.svg.setValue(choiceRow.property, index === 0 ? "" : choiceRow.choices[index - 1])
        }
    }

    // A property's swatch and value; a click asks for another color. Where it is inherited from, a click away.
    component ColorRow: ColumnLayout {
        id: row

        required property string property
        required property string title
        readonly property string value: property === "fill" ? inspector.svg.fill : inspector.svg.stroke
        readonly property color color: inspector.svg.colorOf(value)
        readonly property var origin: {
            return inspector.svg.selection.length >= 0 ? inspector.svg.origin(property) : {};
        }

        Layout.fillWidth: true
        spacing: 2

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Caption {
                text: row.title
            }
            Swatch {
                color: row.color
                onClicked: inspector.colorRequested(row.property, row.color.valid ? row.color : "black")
            }
            Label {
                Layout.fillWidth: true
                elide: Text.ElideRight
                text: row.value !== "" ? row.value : qsTr("inherited")
                color: row.value !== "" ? SystemColors.label : SystemColors.tertiaryLabel
                font.family: "Menlo"
            }
            BarButton {
                implicitWidth: 20
                implicitHeight: 20
                icon.name: "xmark.circle"
                icon.width: 12
                icon.height: 12
                visible: row.value !== ""
                toolTip: qsTr("Inherit")
                onClicked: inspector.svg.setValue(row.property, "")
            }
            BarButton {
                implicitWidth: 20
                implicitHeight: 20
                icon.name: "square.on.square.dashed"
                icon.width: 12
                icon.height: 12
                enabled: row.color.valid
                toolTip: qsTr("Choose All with This Color")
                onClicked: inspector.svg.chooseSame(row.property)
            }
        }
        Label {
            Layout.leftMargin: 64
            visible: inspector.single && row.value === "" && row.origin.index !== -1
            text: row.origin.index === -2 ? qsTr("from a style sheet") : qsTr("from %1").arg(row.origin.label)
            color: SystemColors.controlAccent
            font.pixelSize: 11

            TapHandler {
                enabled: row.origin.index >= 0
                onTapped: inspector.svg.selected = row.origin.index
            }
            HoverHandler {
                cursorShape: row.origin.index >= 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
            }
        }
    }

    component Swatch: AbstractButton {
        id: swatch

        property color color
        property string tip: color.valid ? color.toString() : ""

        implicitWidth: 22
        implicitHeight: 22
        focusPolicy: Qt.NoFocus

        HelpTag {
            text: swatch.tip
        }

        background: Rectangle {
            radius: 5
            color: swatch.color.valid ? swatch.color : "transparent"
            border.color: Qt.alpha(SystemColors.label, swatch.hovered ? 0.5 : 0.2)

            // None, or a gradient: a slash.
            Rectangle {
                anchors.centerIn: parent
                width: parent.width * 1.2
                height: 1.5
                rotation: -45
                color: "#ff3b30"
                visible: !swatch.color.valid
            }
        }
    }

    padding: 12
    background: Rectangle {
        color: Qt.alpha(SystemColors.label, 0.04)

        Rectangle {
            width: 1
            height: parent.height
            color: Qt.alpha(SystemColors.label, 0.12)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        Flickable {
            id: details

            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, inspector.availableHeight * 0.62)
            contentHeight: column.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: OverlayScrollBar {}

            ColumnLayout {
                id: column

                width: details.width
                spacing: 6

                Heading {
                    Layout.topMargin: 0
                    text: inspector.svg.selection.length > 1 ? qsTr("%n Elements", "", inspector.svg.selection.length) : qsTr("Element")
                }
                Label {
                    Layout.fillWidth: true
                    visible: !inspector.chosen
                    wrapMode: Text.Wrap
                    text: qsTr("Click a shape to choose it (Shift: add), or sweep a rectangle; Escape chooses its group, ⌥click the shape below, Tab the next. A drag or the arrows move it, the handles resize and turn it, Delete removes it.")
                    color: SystemColors.secondaryLabel
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    visible: inspector.chosen
                    spacing: 6

                    ColorRow {
                        property: "fill"
                        title: qsTr("Fill")
                    }
                    ColorRow {
                        property: "stroke"
                        title: qsTr("Stroke")
                    }
                    ValueRow {
                        property: "stroke-width"
                        title: qsTr("Width")
                        placeholder: "1"
                    }
                    ChoiceRow {
                        property: "stroke-linecap"
                        title: qsTr("Ends")
                        choices: ["butt", "round", "square"]
                    }
                    ChoiceRow {
                        property: "stroke-linejoin"
                        title: qsTr("Joins")
                        choices: ["miter", "round", "bevel"]
                    }
                    ValueRow {
                        property: "stroke-dasharray"
                        title: qsTr("Dashes")
                        placeholder: qsTr("e.g. 4 2")
                    }
                    ValueRow {
                        property: "opacity"
                        title: qsTr("Opacity")
                        placeholder: "1"
                    }
                    ValueRow {
                        property: "fill-opacity"
                        title: qsTr("Fill Op.")
                        placeholder: "1"
                    }
                    ValueRow {
                        visible: inspector.svg.selectedTag === "text" || inspector.svg.selectedTag === "tspan"
                        property: "font-family"
                        title: qsTr("Font")
                    }
                    ValueRow {
                        visible: inspector.svg.selectedTag === "text" || inspector.svg.selectedTag === "tspan"
                        property: "font-size"
                        title: qsTr("Size")
                    }
                    ChoiceRow {
                        visible: inspector.svg.selectedTag === "text" || inspector.svg.selectedTag === "tspan"
                        property: "font-weight"
                        title: qsTr("Weight")
                        choices: ["normal", "bold", "300", "500", "600", "700", "800"]
                    }
                }

                // Place and size, in the viewBox's units.
                Heading {
                    visible: inspector.chosen
                    text: qsTr("Place and Size")
                }
                GridLayout {
                    id: bounds

                    readonly property rect units: {
                        return inspector.svg.selectionBounds.width >= -1 ? inspector.svg.boundsInUnits() : Qt.rect(0, 0, 0, 0);
                    }

                    function set(x: real, y: real, w: real, h: real) {
                        if (!isNaN(x) && !isNaN(y) && !isNaN(w) && !isNaN(h))
                            inspector.svg.setBoundsInUnits(Qt.rect(x, y, w, h));
                    }

                    Layout.fillWidth: true
                    visible: inspector.chosen
                    columns: 4
                    columnSpacing: 6
                    rowSpacing: 6

                    Repeater {
                        model: ["X", "Y", "W", "H"]

                        delegate: RowLayout {
                            id: boundsCell

                            required property string modelData
                            required property int index
                            readonly property real value: [bounds.units.x, bounds.units.y, bounds.units.width, bounds.units.height][index]

                            Layout.columnSpan: 2
                            Layout.fillWidth: true
                            spacing: 4

                            Label {
                                text: boundsCell.modelData
                                color: SystemColors.secondaryLabel
                            }
                            Field {
                                text: Math.round(boundsCell.value * 100) / 100
                                onCommitted: text => {
                                    const v = Number(text);
                                    if (isNaN(v) || Math.abs(v - boundsCell.value) < 0.005)
                                        return;
                                    const u = bounds.units;
                                    const all = [u.x, u.y, u.width, u.height];
                                    all[boundsCell.index] = v;
                                    bounds.set(all[0], all[1], all[2], all[3]);
                                }
                            }
                        }
                    }
                }

                // The element's own attributes.
                Heading {
                    visible: inspector.single
                    text: inspector.svg.selectedTag !== "" ? qsTr("<%1>").arg(inspector.svg.selectedTag) : ""
                    textFormat: Text.PlainText
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: inspector.single
                    spacing: 6

                    Caption {
                        text: qsTr("id")
                    }
                    Field {
                        text: inspector.svg.selectedId
                        font.family: "Menlo"
                        onCommitted: text => inspector.svg.renameId(text)
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: inspector.single
                    spacing: 6

                    Caption {
                        text: qsTr("Label")
                    }
                    Field {
                        text: inspector.svg.selectedLabel
                        placeholderText: qsTr("For the layers")
                        onCommitted: text => {
                            if (text !== inspector.svg.selectedLabel)
                                inspector.svg.setLabel(text);
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: inspector.single && inspector.svg.selectedClasses !== ""
                    spacing: 6

                    Caption {
                        text: qsTr("class")
                    }
                    Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: inspector.svg.selectedClasses
                        font.family: "Menlo"
                    }
                }
                Repeater {
                    model: inspector.single ? inspector.svg.selectedAttributes : []

                    delegate: RowLayout {
                        id: attributeRow

                        required property var modelData

                        Layout.fillWidth: true
                        spacing: 6

                        Caption {
                            text: attributeRow.modelData.name
                            font.family: "Menlo"
                        }
                        Field {
                            text: attributeRow.modelData.value
                            font.family: "Menlo"
                            onCommitted: text => {
                                if (text !== attributeRow.modelData.value)
                                    inspector.svg.setAttributeValue(attributeRow.modelData.name, text);
                            }
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: inspector.svg.hasContent
                    spacing: 6

                    Caption {
                        text: qsTr("Text")
                    }
                    Field {
                        text: inspector.svg.selectedContent
                        onCommitted: text => {
                            if (text !== inspector.svg.selectedContent)
                                inspector.svg.setContent(text);
                        }
                    }
                }

                // The gradient the fill (else the stroke) uses.
                Heading {
                    visible: inspector.single && inspector.svg.gradientStops.length > 0
                    text: qsTr("Gradient")
                }
                Repeater {
                    model: inspector.single ? inspector.svg.gradientStops : []

                    delegate: RowLayout {
                        id: stopRow

                        required property var modelData

                        Layout.fillWidth: true
                        spacing: 6

                        Swatch {
                            color: stopRow.modelData.color
                            onClicked: inspector.stopColorRequested(stopRow.modelData)
                        }
                        Field {
                            Layout.preferredWidth: 60
                            text: stopRow.modelData.offset
                            placeholderText: qsTr("offset")
                            onCommitted: text => {
                                if (text !== stopRow.modelData.offset)
                                    inspector.svg.setStop(stopRow.modelData.index, text, stopRow.modelData.color, stopRow.modelData.opacity);
                            }
                        }
                        Field {
                            Layout.preferredWidth: 60
                            text: stopRow.modelData.opacity
                            placeholderText: qsTr("opacity")
                            onCommitted: text => {
                                if (text !== stopRow.modelData.opacity)
                                    inspector.svg.setStop(stopRow.modelData.index, stopRow.modelData.offset, stopRow.modelData.color, text);
                            }
                        }
                        BarButton {
                            implicitWidth: 20
                            implicitHeight: 20
                            icon.name: "minus"
                            icon.width: 11
                            icon.height: 11
                            toolTip: qsTr("Remove Stop")
                            enabled: inspector.svg.gradientStops.length > 1
                            onClicked: inspector.svg.removeStop(stopRow.modelData.index)
                        }
                    }
                }
                Button {
                    visible: inspector.single && inspector.svg.gradientStops.length > 0
                    focusPolicy: Qt.NoFocus
                    text: qsTr("Add Stop")
                    onClicked: inspector.svg.addStop()
                }

                RowLayout {
                    visible: inspector.chosen
                    spacing: 6

                    Button {
                        focusPolicy: Qt.NoFocus
                        text: qsTr("Choose Its Group")
                        onClicked: inspector.svg.selectParent()
                    }
                    Button {
                        focusPolicy: Qt.NoFocus
                        text: qsTr("Remove")
                        onClicked: inspector.svg.removeSelected()
                    }
                }

                Heading {
                    text: qsTr("Colors")
                    visible: inspector.svg.colors.length > 0
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 6
                    visible: inspector.svg.colors.length > 0

                    Repeater {
                        model: inspector.svg.colors

                        delegate: Swatch {
                            required property color modelData

                            color: modelData
                            tip: qsTr("%1: click to replace it everywhere").arg(modelData.toString())
                            onClicked: inspector.colorRequested("", modelData)
                        }
                    }
                }

                // As an icon shows: small, on light and dark.
                Heading {
                    text: qsTr("Sizes")
                }
                Repeater {
                    model: ["white", "#1e1e1e"]

                    delegate: Rectangle {
                        id: sizes

                        required property string modelData

                        Layout.fillWidth: true
                        implicitHeight: 76
                        radius: 6
                        color: modelData
                        border.color: Qt.alpha(SystemColors.label, 0.12)

                        Row {
                            anchors.centerIn: parent
                            spacing: 14

                            Repeater {
                                model: [16, 24, 32, 64]

                                delegate: SvgThumbnail {
                                    required property int modelData

                                    anchors.verticalCenter: parent.verticalCenter
                                    width: modelData
                                    height: modelData
                                    model: inspector.svg
                                }
                            }
                        }
                    }
                }
            }
        }

        Heading {
            text: qsTr("Layers")
        }
        ListView {
            id: layers

            // The row being dragged and where it would go.
            property int dragged: -1

            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: inspector.svg.layers
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: OverlayScrollBar {}

            delegate: ItemDelegate {
                id: entry

                required property var modelData
                readonly property bool chosen: inspector.svg.selection.includes(modelData.index)

                width: layers.width
                height: 24
                focusPolicy: Qt.NoFocus
                leftPadding: 4 + 12 * Math.max(0, modelData.depth - 1)
                onClicked: {
                    inspector.svg.choose(entry.modelData.index, false);
                    inspector.activated();
                }

                // Shift or ⌘: added to the selection.
                TapHandler {
                    acceptedModifiers: Qt.ShiftModifier | Qt.ControlModifier
                    onTapped: {
                        inspector.svg.choose(entry.modelData.index, true);
                        inspector.activated();
                    }
                }
                TapHandler {
                    acceptedButtons: Qt.RightButton
                    onTapped: {
                        if (!entry.chosen)
                            inspector.svg.choose(entry.modelData.index, false);
                        inspector.activated();
                        inspector.contextMenuRequested();
                    }
                }
                DragHandler {
                    id: rowDrag

                    target: null
                    yAxis.enabled: true
                    xAxis.enabled: false
                    onActiveChanged: {
                        if (active) {
                            layers.dragged = entry.modelData.index;
                            return;
                        }
                        const at = entry.mapToItem(layers.contentItem, 0, centroid.position.y);
                        const over = layers.itemAt(0, at.y) as ItemDelegate;
                        const target = layers.indexAt(0, at.y);
                        if (over !== null && target >= 0) {
                            const local = over.mapFromItem(layers.contentItem, 0, at.y);
                            // Layers list the document's order: lower rows are drawn later, above.
                            inspector.svg.moveLayer(layers.dragged, inspector.svg.layers[target].index, local.y > over.height / 2);
                        }
                        layers.dragged = -1;
                    }
                }

                background: Rectangle {
                    radius: 4
                    color: entry.chosen ? Qt.alpha(SystemColors.controlAccent, 0.25) : entry.hovered || entry.modelData.index === inspector.svg.hovered ? Qt.alpha(SystemColors.label, 0.06) : "transparent"
                    opacity: layers.dragged === entry.modelData.index ? 0.5 : 1
                }
                contentItem: RowLayout {
                    spacing: 2

                    // A group's elements shown or not.
                    BarButton {
                        implicitWidth: 16
                        implicitHeight: 16
                        opacity: entry.modelData.group ? 1 : 0
                        enabled: entry.modelData.group
                        icon.name: entry.modelData.collapsed ? "chevron.right" : "chevron.down"
                        icon.width: 9
                        icon.height: 9
                        toolTip: entry.modelData.collapsed ? qsTr("Expand") : qsTr("Collapse")
                        onClicked: inspector.svg.toggleCollapsed(entry.modelData.index)
                    }
                    BarButton {
                        implicitWidth: 20
                        implicitHeight: 20
                        icon.name: entry.modelData.hidden ? "eye.slash" : "eye"
                        icon.width: 13
                        icon.height: 13
                        toolTip: entry.modelData.hidden ? qsTr("Show") : qsTr("Hide While Looking")
                        onClicked: inspector.svg.toggleHidden(entry.modelData.index)
                    }
                    Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: entry.modelData.label
                        color: entry.modelData.hidden ? SystemColors.tertiaryLabel : entry.modelData.name === "g" ? SystemColors.label : SystemColors.secondaryLabel
                        font.bold: entry.modelData.name === "g"
                    }
                    Label {
                        visible: entry.modelData.collapsed
                        text: entry.modelData.group ? "…" : ""
                        color: SystemColors.tertiaryLabel
                    }
                }
            }
        }
    }
}
