pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Rask.Controls
import Rask.Platform

// Beside an Icon Composer icon: its background, its groups and layers (the
// first on top), each shown or hidden; the one chosen's values: a group's
// shadow, translucency, specular highlight and opacity, a layer's Liquid
// Glass and opacity, its image opened in Kode to be edited.
Pane {
    id: inspector

    required property IconEditor icon
    property int groupIndex: -1
    property int layerIndex: -1

    // Groups and layers in one list: each {group, layer (-1: the group), name, image, hidden}.
    readonly property var rows: [].concat(...icon.groups.map((group, groupIndex) => [
            {
                group: groupIndex,
                layer: -1,
                name: group.name !== "" ? group.name : qsTr("Group %1").arg(groupIndex + 1),
                image: "",
                hidden: group.hidden
            }
        ].concat(group.layers.map((layer, layerIndex) => ({
                    group: groupIndex,
                    layer: layerIndex,
                    name: layer.name !== "" ? layer.name : layer.image,
                    image: layer.image,
                    hidden: layer.hidden
                })))))
    readonly property var chosenGroup: groupIndex >= 0 && groupIndex < icon.groups.length ? icon.groups[groupIndex] : null
    readonly property var chosenLayer: chosenGroup !== null && layerIndex >= 0 && layerIndex < chosenGroup.layers.length ? chosenGroup.layers[layerIndex] : null

    // The fill's color, asked of the system's color panel.
    signal colorRequested(color from)
    // A layer's image, to be edited in Kode.
    signal imageRequested(string image)

    component Heading: Label {
        Layout.topMargin: 6
        font.bold: true
    }
    component Caption: Label {
        Layout.preferredWidth: 78
        color: SystemColors.secondaryLabel
    }
    // A value from 0 to 1, set when the slider is let go (one undo step).
    component Amount: Slider {
        required property real amount
        required property string key

        Layout.fillWidth: true
        from: 0
        to: 1
        value: amount
        onPressedChanged: {
            if (!pressed && value !== amount)
                inspector.icon.setValue(inspector.groupIndex, inspector.layerIndex, key, value);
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
            text: qsTr("Background")
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            ComboBox {
                id: fillKind

                readonly property list<string> kinds: ["", "automatic-gradient", "solid"]

                Layout.fillWidth: true
                focusPolicy: Qt.NoFocus
                model: [qsTr("System"), qsTr("Gradient"), qsTr("Solid")]
                currentIndex: Math.max(0, kinds.indexOf(inspector.icon.fillKind))
                onActivated: index => inspector.icon.setFill(kinds[index], inspector.icon.fillColor.valid ? inspector.icon.fillColor : "#4a90e2")
            }
            AbstractButton {
                id: swatch

                implicitWidth: 22
                implicitHeight: 22
                enabled: inspector.icon.fillKind !== ""
                focusPolicy: Qt.NoFocus
                onClicked: inspector.colorRequested(inspector.icon.fillColor)

                HelpTag {
                    text: qsTr("Its color")
                }

                background: Rectangle {
                    radius: 5
                    opacity: swatch.enabled ? 1 : 0.4
                    color: inspector.icon.fillColor.valid ? inspector.icon.fillColor : "transparent"
                    border.color: Qt.alpha(SystemColors.label, swatch.hovered ? 0.5 : 0.2)
                }
            }
        }

        Heading {
            text: qsTr("Groups and Layers")
        }
        ListView {
            id: list

            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 72
            clip: true
            model: inspector.rows
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: OverlayScrollBar {}

            delegate: ItemDelegate {
                id: entry

                required property var modelData
                readonly property bool isGroup: modelData.layer < 0
                readonly property bool chosen: modelData.group === inspector.groupIndex && modelData.layer === inspector.layerIndex

                width: list.width
                height: 24
                focusPolicy: Qt.NoFocus
                leftPadding: isGroup ? 4 : 20
                onClicked: {
                    inspector.groupIndex = modelData.group;
                    inspector.layerIndex = modelData.layer;
                }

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
                        toolTip: entry.modelData.hidden ? qsTr("Show") : qsTr("Hide")
                        onClicked: inspector.icon.setValue(entry.modelData.group, entry.modelData.layer, "hidden", entry.modelData.hidden ? undefined : true)
                    }
                    Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: entry.modelData.name
                        color: entry.modelData.hidden ? SystemColors.tertiaryLabel : entry.isGroup ? SystemColors.label : SystemColors.secondaryLabel
                        font.bold: entry.isGroup
                    }
                    BarButton {
                        implicitWidth: 20
                        implicitHeight: 20
                        visible: !entry.isGroup && entry.modelData.image.toLowerCase().endsWith(".svg")
                        icon.name: "pencil"
                        icon.width: 13
                        icon.height: 13
                        toolTip: qsTr("Edit Its Image in Kode")
                        onClicked: inspector.imageRequested(entry.modelData.image)
                    }
                }
            }
        }

        // The group chosen.
        GridLayout {
            Layout.fillWidth: true
            visible: inspector.chosenGroup !== null && inspector.layerIndex < 0
            columns: 2
            columnSpacing: 8
            rowSpacing: 6

            Caption {
                text: qsTr("Shadow")
            }
            ComboBox {
                readonly property list<string> kinds: ["none", "neutral", "layer-color"]

                Layout.fillWidth: true
                focusPolicy: Qt.NoFocus
                model: [qsTr("None"), qsTr("Neutral"), qsTr("Chromatic")]
                currentIndex: Math.max(0, kinds.indexOf(inspector.chosenGroup?.shadowKind ?? "neutral"))
                onActivated: index => inspector.icon.setValue(inspector.groupIndex, -1, "shadow.kind", kinds[index])
            }
            Item {
                implicitWidth: 1
            }
            Amount {
                amount: inspector.chosenGroup?.shadowOpacity ?? 0.5
                key: "shadow.opacity"
                enabled: (inspector.chosenGroup?.shadowKind ?? "neutral") !== "none"
            }
            Caption {
                text: qsTr("Translucency")
            }
            Switch {
                checked: inspector.chosenGroup?.translucent ?? false
                onToggled: inspector.icon.setValue(inspector.groupIndex, -1, "translucency.enabled", checked)
            }
            Item {
                implicitWidth: 1
            }
            Amount {
                amount: inspector.chosenGroup?.translucency ?? 0.5
                key: "translucency.value"
                enabled: inspector.chosenGroup?.translucent ?? false
            }
            Caption {
                text: qsTr("Specular")
            }
            Switch {
                checked: inspector.chosenGroup?.specular ?? true
                onToggled: inspector.icon.setValue(inspector.groupIndex, -1, "specular", checked)
            }
            Caption {
                text: qsTr("Opacity")
            }
            Amount {
                amount: inspector.chosenGroup?.opacity ?? 1
                key: "opacity"
            }
        }

        // The layer chosen.
        GridLayout {
            Layout.fillWidth: true
            visible: inspector.chosenLayer !== null
            columns: 2
            columnSpacing: 8
            rowSpacing: 6

            Caption {
                text: qsTr("Liquid Glass")
            }
            Switch {
                checked: inspector.chosenLayer?.glass ?? true
                onToggled: inspector.icon.setValue(inspector.groupIndex, inspector.layerIndex, "glass", checked)
            }
            Caption {
                text: qsTr("Opacity")
            }
            Amount {
                amount: inspector.chosenLayer?.opacity ?? 1
                key: "opacity"
            }
        }
        Label {
            Layout.fillWidth: true
            visible: inspector.chosenGroup === null
            wrapMode: Text.Wrap
            text: qsTr("Choose a group or a layer for its values. Values set apart for an appearance stay as Icon Composer made them.")
            color: SystemColors.secondaryLabel
            font.pointSize: 11
        }
    }
}
