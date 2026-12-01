pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Rask.Platform

// The adjustments a MultiEffect shows live over the image: light, color,
// blur, and a few looks made of them. Apply bakes them into the image.
Pane {
    id: panel

    property real brightness: 0
    property real contrast: 0
    property real saturation: 0
    property real blur: 0
    // Toward `tint` (a look's), 0 to 1.
    property real colorization: 0
    property color tint: "#704214"

    readonly property bool changed: brightness !== 0 || contrast !== 0 || saturation !== 0 || blur !== 0 || colorization !== 0

    signal applyRequested
    signal closeRequested
    // Edits made at once.
    signal invertRequested
    signal sharpenRequested

    function reset() {
        brightness = 0;
        contrast = 0;
        saturation = 0;
        blur = 0;
        colorization = 0;
    }

    // Each look: its settings over none.
    function look(settings: var) {
        reset();
        for (const key in settings)
            panel[key] = settings[key];
    }

    padding: 14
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
        spacing: 10

        Label {
            text: qsTr("Adjust")
            font.bold: true
        }

        Repeater {
            model: [
                {
                    key: "brightness",
                    title: qsTr("Brightness"),
                    from: -1
                },
                {
                    key: "contrast",
                    title: qsTr("Contrast"),
                    from: -1
                },
                {
                    key: "saturation",
                    title: qsTr("Saturation"),
                    from: -1
                },
                {
                    key: "blur",
                    title: qsTr("Blur"),
                    from: 0
                }
            ]

            delegate: ColumnLayout {
                id: setting

                required property var modelData

                Layout.fillWidth: true
                spacing: 2

                RowLayout {
                    Layout.fillWidth: true

                    Label {
                        Layout.fillWidth: true
                        text: setting.modelData.title
                        color: SystemColors.secondaryLabel
                    }
                    Label {
                        text: Math.round(panel[setting.modelData.key] * 100)
                        color: SystemColors.tertiaryLabel
                        font.features: {
                            "tnum": 1
                        }
                    }
                }
                Slider {
                    Layout.fillWidth: true
                    from: setting.modelData.from
                    to: 1
                    value: panel[setting.modelData.key]
                    onMoved: panel[setting.modelData.key] = value
                }
            }
        }

        Label {
            Layout.topMargin: 6
            text: qsTr("Looks")
            color: SystemColors.secondaryLabel
        }
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 6
            rowSpacing: 6

            Repeater {
                model: [
                    {
                        title: qsTr("None"),
                        settings: {}
                    },
                    {
                        title: qsTr("Mono"),
                        settings: {
                            saturation: -1,
                            contrast: 0.1
                        }
                    },
                    {
                        title: qsTr("Sepia"),
                        settings: {
                            saturation: -1,
                            colorization: 0.45,
                            tint: "#704214"
                        }
                    },
                    {
                        title: qsTr("Vivid"),
                        settings: {
                            saturation: 0.45,
                            contrast: 0.15
                        }
                    },
                    {
                        title: qsTr("Warm"),
                        settings: {
                            colorization: 0.18,
                            tint: "#ff9a3c"
                        }
                    },
                    {
                        title: qsTr("Cool"),
                        settings: {
                            colorization: 0.18,
                            tint: "#3c8dff"
                        }
                    }
                ]

                delegate: Button {
                    required property var modelData

                    Layout.fillWidth: true
                    focusPolicy: Qt.NoFocus
                    text: modelData.title
                    onClicked: panel.look(modelData.settings)
                }
            }
        }

        Label {
            Layout.topMargin: 6
            text: qsTr("At once")
            color: SystemColors.secondaryLabel
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Button {
                Layout.fillWidth: true
                focusPolicy: Qt.NoFocus
                text: qsTr("Sharpen")
                onClicked: panel.sharpenRequested()
            }
            Button {
                Layout.fillWidth: true
                focusPolicy: Qt.NoFocus
                text: qsTr("Invert")
                onClicked: panel.invertRequested()
            }
        }

        Item {
            Layout.fillHeight: true
        }

        RowLayout {
            Layout.fillWidth: true

            Button {
                Layout.fillWidth: true
                focusPolicy: Qt.NoFocus
                text: qsTr("Cancel")
                onClicked: panel.closeRequested()
            }
            Button {
                Layout.fillWidth: true
                focusPolicy: Qt.NoFocus
                text: qsTr("Apply")
                highlighted: true
                enabled: panel.changed
                onClicked: panel.applyRequested()
            }
        }
    }
}
