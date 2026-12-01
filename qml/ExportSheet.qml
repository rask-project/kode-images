pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import Rask.Controls
import Rask.Platform

// Export: the format (macOS and Windows icons too: every size in one file),
// a lossy format's quality, the scale, and how large the file would be;
// then where. Metadata is never written.
Sheet {
    id: exportSheet

    required property ImageEditor editor

    readonly property var formats: [
        {
            title: qsTr("PNG"),
            suffix: "png",
            lossy: false,
            icon: false
        },
        {
            title: qsTr("JPEG"),
            suffix: "jpg",
            lossy: true,
            icon: false
        },
        {
            title: qsTr("WebP"),
            suffix: "webp",
            lossy: true,
            icon: false
        },
        {
            title: qsTr("HEIC"),
            suffix: "heic",
            lossy: true,
            icon: false
        },
        {
            title: qsTr("TIFF"),
            suffix: "tiff",
            lossy: false,
            icon: false
        },
        {
            title: qsTr("macOS Icon (.icns)"),
            suffix: "icns",
            lossy: false,
            icon: true
        },
        {
            title: qsTr("Windows Icon, Favicon (.ico)"),
            suffix: "ico",
            lossy: false,
            icon: true
        }
    ]
    readonly property var format: formats[formatBox.currentIndex]
    readonly property list<real> scales: [1, 0.75, 0.5, 1 / 3, 0.25, 2]
    readonly property real outputScale: format.icon ? 1 : scales[scaleBox.currentIndex]
    property real estimate: -1

    signal exported(string error)

    function sizeText(bytes: real): string {
        if (bytes < 0)
            return "";
        if (bytes < 1024)
            return qsTr("%1 bytes").arg(bytes);
        if (bytes < 1024 * 1024)
            return qsTr("%1 KB").arg(Math.round(bytes / 1024));
        return qsTr("%1 MB").arg((bytes / (1024 * 1024)).toFixed(1));
    }

    function remeasure() {
        estimate = -1;
        measuring.restart();
    }

    maximumWidth: 440
    onOpened: remeasure()
    onOutputScaleChanged: remeasure()
    onFormatChanged: remeasure()

    Timer {
        id: measuring

        interval: 250
        onTriggered: {
            if (exportSheet.opened)
                exportSheet.editor.estimate(exportSheet.format.suffix === "jpg" ? "jpeg" : exportSheet.format.suffix, quality.value, exportSheet.outputScale);
        }
    }
    Connections {
        target: exportSheet.editor

        function onEstimated(bytes: real, error: string) {
            exportSheet.estimate = bytes;
        }
    }

    contentItem: ColumnLayout {
        spacing: 12

        Label {
            text: qsTr("Export")
            font.bold: true
            color: SystemColors.label
        }
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 10
            rowSpacing: 8

            Label {
                text: qsTr("Format")
            }
            ComboBox {
                id: formatBox

                Layout.fillWidth: true
                focusPolicy: Qt.NoFocus
                model: exportSheet.formats.map(format => format.title)
            }
            Label {
                text: qsTr("Quality")
                visible: exportSheet.format.lossy
            }
            RowLayout {
                visible: exportSheet.format.lossy

                Slider {
                    id: quality

                    Layout.fillWidth: true
                    from: 10
                    to: 100
                    stepSize: 1
                    value: 85
                    onMoved: exportSheet.remeasure()
                }
                Label {
                    Layout.preferredWidth: 28
                    text: Math.round(quality.value)
                    color: SystemColors.secondaryLabel
                    font.features: {
                        "tnum": 1
                    }
                }
            }
            Label {
                text: qsTr("Size")
                visible: !exportSheet.format.icon
            }
            ComboBox {
                id: scaleBox

                Layout.fillWidth: true
                visible: !exportSheet.format.icon
                focusPolicy: Qt.NoFocus
                model: exportSheet.scales.map(scale => qsTr("%1% (%2 × %3)").arg(Math.round(scale * 100)).arg(Math.max(1, Math.round(exportSheet.editor.size.width * scale))).arg(Math.max(1, Math.round(exportSheet.editor.size.height * scale))))
            }
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: SystemColors.secondaryLabel
            text: exportSheet.format.icon ? qsTr("Every size from 16 to %1 pixels, square: transparent around a wide image.").arg(exportSheet.format.suffix === "icns" ? 1024 : 256) : exportSheet.estimate >= 0 ? qsTr("About %1. Metadata (camera, place) is not written.").arg(exportSheet.sizeText(exportSheet.estimate)) : qsTr("Measuring…")
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Item {
                Layout.fillWidth: true
            }
            Button {
                text: qsTr("Cancel")
                onClicked: exportSheet.close()
            }
            Button {
                text: qsTr("Export…")
                highlighted: true
                onClicked: fileDialog.open()
            }
        }
    }

    FileDialog {
        id: fileDialog

        title: qsTr("Export Image")
        fileMode: FileDialog.SaveFile
        defaultSuffix: exportSheet.format.suffix
        nameFilters: [qsTr("%1 (*.%2)").arg(exportSheet.format.title).arg(exportSheet.format.suffix)]
        onAccepted: {
            exportSheet.editor.exportTo(selectedFile, Math.round(quality.value), exportSheet.outputScale);
            exportSheet.close();
        }
    }
}
