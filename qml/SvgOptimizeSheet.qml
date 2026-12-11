pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Rask.Controls
import Rask.Platform

// Optimize: comments, editors' data, empty groups and unused definitions
// taken out, numbers rounded and colors shortened; the size before and after.
Sheet {
    id: optimizeSheet

    required property SvgModel svg

    function kilobytes(bytes: real): string {
        return bytes < 1024 ? qsTr("%1 bytes").arg(bytes) : qsTr("%1 KB").arg((bytes / 1024).toFixed(1));
    }

    maximumWidth: 440

    contentItem: ColumnLayout {
        spacing: 12

        Label {
            text: qsTr("Optimize")
            font.bold: true
            color: SystemColors.label
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Takes out comments, editors' data (Inkscape, Illustrator, Sketch, Figma), metadata, empty groups and unused definitions; rounds numbers and shortens colors. Undo brings it back.")
            color: SystemColors.secondaryLabel
        }
        RowLayout {
            spacing: 8

            Label {
                text: qsTr("Decimals")
            }
            SpinBox {
                id: decimals

                from: 0
                to: 8
                value: 3
                editable: true
            }
        }
        Label {
            readonly property real before: optimizeSheet.svg.size()
            readonly property real after: optimizeSheet.svg.optimizedSize(decimals.value)

            text: qsTr("%1 → %2 (%3% smaller)").arg(optimizeSheet.kilobytes(before)).arg(optimizeSheet.kilobytes(after)).arg(before > 0 ? Math.round((1 - after / before) * 100) : 0)
            font.features: {
                "tnum": 1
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
                onClicked: optimizeSheet.close()
            }
            Button {
                text: qsTr("Optimize")
                highlighted: true
                onClicked: {
                    optimizeSheet.svg.optimize(decimals.value);
                    optimizeSheet.close();
                }
            }
        }
    }
}
