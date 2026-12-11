pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Rask.Controls
import Rask.Platform

// Canvas Size: the root's width, height and viewBox.
Sheet {
    id: canvasSheet

    required property SvgModel svg

    maximumWidth: 440
    onOpened: {
        widthField.text = Math.round(svg.imageSize.width * 1000) / 1000;
        heightField.text = Math.round(svg.imageSize.height * 1000) / 1000;
        const box = svg.viewBox;
        viewBoxField.text = [box.x, box.y, box.width, box.height].map(v => Math.round(v * 1000) / 1000).join(" ");
    }

    contentItem: ColumnLayout {
        spacing: 12

        Label {
            text: qsTr("Canvas Size")
            font.bold: true
            color: SystemColors.label
        }
        GridLayout {
            columns: 2
            columnSpacing: 8
            rowSpacing: 8

            Label {
                text: qsTr("Width")
            }
            FilledTextField {
                id: widthField

                Layout.fillWidth: true
            }
            Label {
                text: qsTr("Height")
            }
            FilledTextField {
                id: heightField

                Layout.fillWidth: true
            }
            Label {
                text: qsTr("viewBox")
            }
            FilledTextField {
                id: viewBoxField

                Layout.fillWidth: true
                font.family: "Menlo"
            }
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("An empty width or height is taken away: the viewBox gives the size.")
            color: SystemColors.secondaryLabel
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Item {
                Layout.fillWidth: true
            }
            Button {
                text: qsTr("Cancel")
                onClicked: canvasSheet.close()
            }
            Button {
                text: qsTr("Change")
                highlighted: true
                onClicked: {
                    canvasSheet.svg.setCanvas(Number(widthField.text) || 0, Number(heightField.text) || 0, viewBoxField.text);
                    canvasSheet.close();
                }
            }
        }
    }
}
