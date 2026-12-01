pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Rask.Platform

// Margins around the image (as many pixels each side, or to make it
// square), of a color; and Trim, the border taken away.
Popup {
    id: canvasPopup

    required property ImageEditor editor
    // The last color picked with the eyedropper, offered too.
    property color picked: "transparent"

    readonly property var colors: ["transparent", "white", "black"].concat(picked.a > 0 ? [picked] : [])
    property color color: "transparent"

    padding: 14
    focus: true

    ColumnLayout {
        spacing: 10

        Label {
            text: qsTr("Canvas")
            font.bold: true
        }
        RowLayout {
            spacing: 8

            Label {
                text: qsTr("Margin")
            }
            SpinBox {
                id: margin

                from: 0
                to: 4096
                value: 16
                editable: true
            }
            Label {
                text: qsTr("px")
                color: SystemColors.secondaryLabel
            }
        }
        CheckBox {
            id: square

            text: qsTr("Make it square")
        }
        RowLayout {
            spacing: 6

            Label {
                text: qsTr("Color")
            }
            Repeater {
                model: canvasPopup.colors

                delegate: AbstractButton {
                    id: swatch

                    required property color modelData

                    implicitWidth: 24
                    implicitHeight: 24
                    focusPolicy: Qt.NoFocus
                    onClicked: canvasPopup.color = modelData

                    background: Rectangle {
                        radius: 5
                        color: swatch.modelData.a > 0 ? swatch.modelData : "transparent"
                        border.width: Qt.colorEqual(canvasPopup.color, swatch.modelData) ? 2 : 1
                        border.color: Qt.colorEqual(canvasPopup.color, swatch.modelData) ? SystemColors.controlAccent : Qt.alpha(SystemColors.label, 0.25)

                        Image {
                            anchors.fill: parent
                            anchors.margins: 2
                            visible: swatch.modelData.a === 0
                            source: "checker.svg"
                            sourceSize: Qt.size(8, 8)
                            fillMode: Image.Tile
                            opacity: 0.6
                        }
                    }
                }
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 6

            Button {
                text: qsTr("Trim Border")
                onClicked: {
                    canvasPopup.editor.trim();
                    canvasPopup.close();
                }
            }
            Item {
                Layout.preferredWidth: 12
            }
            Button {
                text: qsTr("Cancel")
                onClicked: canvasPopup.close()
            }
            Button {
                text: qsTr("Add")
                highlighted: true
                onClicked: {
                    const w = canvasPopup.editor.size.width, h = canvasPopup.editor.size.height, m = margin.value;
                    const side = Math.max(w, h);
                    const extraX = square.checked ? (side - w) : 0, extraY = square.checked ? (side - h) : 0;
                    canvasPopup.editor.pad(m + Math.floor(extraX / 2), m + Math.floor(extraY / 2), m + Math.ceil(extraX / 2), m + Math.ceil(extraY / 2), canvasPopup.color);
                    canvasPopup.close();
                }
            }
        }
    }
}
