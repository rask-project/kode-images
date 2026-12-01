pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Rask.Controls
import Rask.Platform

// Resize: the new width and height in pixels, in proportion or not, or a percentage.
Sheet {
    id: resizeSheet

    required property ImageEditor editor
    property bool keepRatio: true

    maximumWidth: 440
    onOpened: {
        widthBox.value = resizeSheet.editor.size.width;
        heightBox.value = resizeSheet.editor.size.height;
    }

    contentItem: ColumnLayout {
        spacing: 12

        Label {
            text: qsTr("Resize")
            font.bold: true
            color: SystemColors.label
        }
        GridLayout {
            columns: 3
            columnSpacing: 8
            rowSpacing: 6

            Label {
                text: qsTr("Width")
            }
            SpinBox {
                id: widthBox

                from: 1
                to: 32768
                editable: true
                onValueModified: {
                    if (resizeSheet.keepRatio && resizeSheet.editor.size.width > 0)
                        heightBox.value = Math.max(1, Math.round(value * resizeSheet.editor.size.height / resizeSheet.editor.size.width));
                }
            }
            Label {
                text: qsTr("px")
                color: SystemColors.secondaryLabel
            }
            Label {
                text: qsTr("Height")
            }
            SpinBox {
                id: heightBox

                from: 1
                to: 32768
                editable: true
                onValueModified: {
                    if (resizeSheet.keepRatio && resizeSheet.editor.size.height > 0)
                        widthBox.value = Math.max(1, Math.round(value * resizeSheet.editor.size.width / resizeSheet.editor.size.height));
                }
            }
            Label {
                text: qsTr("px")
                color: SystemColors.secondaryLabel
            }
        }
        CheckBox {
            text: qsTr("Keep proportions")
            checked: resizeSheet.keepRatio
            onToggled: resizeSheet.keepRatio = checked
        }
        RowLayout {
            spacing: 6

            Repeater {
                model: [25, 50, 200]

                delegate: Button {
                    required property int modelData

                    text: qsTr("%1%").arg(modelData)
                    focusPolicy: Qt.NoFocus
                    onClicked: {
                        widthBox.value = Math.max(1, Math.round(resizeSheet.editor.size.width * modelData / 100));
                        heightBox.value = Math.max(1, Math.round(resizeSheet.editor.size.height * modelData / 100));
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Item {
                Layout.fillWidth: true
            }
            Button {
                text: qsTr("Cancel")
                onClicked: resizeSheet.close()
            }
            Button {
                text: qsTr("Resize")
                highlighted: true
                onClicked: {
                    resizeSheet.editor.resize(Qt.size(widthBox.value, heightBox.value));
                    resizeSheet.close();
                }
            }
        }
    }
}
