pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Rask.Controls
import Rask.Platform

// Beside an SVG's preview: the element chosen (its fill and stroke), the
// colors the file uses (one replaced everywhere) and its groups and shapes,
// each hidden while looking.
Pane {
    id: inspector

    required property SvgPreview svg

    // A color for `property` of the element chosen, or ("") in place of `from` everywhere.
    signal colorRequested(string property, color from)

    component Heading: Label {
        Layout.topMargin: 6
        font.bold: true
    }

    // A property's swatch and value; a click asks for another color.
    component ColorRow: RowLayout {
        id: row

        required property string property
        required property string title
        readonly property string value: property === "fill" ? inspector.svg.fill : inspector.svg.stroke
        readonly property color color: inspector.svg.colorOf(value)

        Layout.fillWidth: true
        spacing: 8

        Label {
            Layout.preferredWidth: 46
            text: row.title
            color: SystemColors.secondaryLabel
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

        Heading {
            Layout.topMargin: 0
            text: qsTr("Element")
        }
        Label {
            Layout.fillWidth: true
            visible: inspector.svg.selected < 0
            wrapMode: Text.Wrap
            text: qsTr("Click a shape to choose it; Escape chooses its group.")
            color: SystemColors.secondaryLabel
        }
        ColumnLayout {
            Layout.fillWidth: true
            visible: inspector.svg.selected >= 0
            spacing: 6

            ColorRow {
                property: "fill"
                title: qsTr("Fill")
            }
            ColorRow {
                property: "stroke"
                title: qsTr("Stroke")
            }
            Button {
                focusPolicy: Qt.NoFocus
                text: qsTr("Choose Its Group")
                onClicked: inspector.svg.selectParent()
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

        Heading {
            text: qsTr("Layers")
        }
        ListView {
            id: layers

            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: inspector.svg.layers
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: OverlayScrollBar {}

            delegate: ItemDelegate {
                id: entry

                required property var modelData
                readonly property bool chosen: modelData.index === inspector.svg.selected

                width: layers.width
                height: 24
                focusPolicy: Qt.NoFocus
                leftPadding: 4 + 12 * Math.max(0, modelData.depth - 1)
                onClicked: inspector.svg.selected = modelData.index

                background: Rectangle {
                    radius: 4
                    color: entry.chosen ? Qt.alpha(SystemColors.controlAccent, 0.25) : entry.hovered ? Qt.alpha(SystemColors.label, 0.06) : "transparent"
                }
                contentItem: RowLayout {
                    spacing: 4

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
                }
            }
        }
    }
}
