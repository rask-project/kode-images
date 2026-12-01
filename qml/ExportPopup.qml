pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import Rask.Platform

// Export: the format (macOS and Windows icons too: every size in one file),
// a lossy format's quality, the scale, and how large the file would be;
// then where. Metadata is never written.
Popup {
    id: exportPopup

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

    padding: 14
    focus: true
    onOpened: remeasure()
    onOutputScaleChanged: remeasure()
    onFormatChanged: remeasure()

    Timer {
        id: measuring

        interval: 250
        onTriggered: {
            if (exportPopup.opened)
                exportPopup.editor.estimate(exportPopup.format.suffix === "jpg" ? "jpeg" : exportPopup.format.suffix, quality.value, exportPopup.outputScale);
        }
    }
    Connections {
        target: exportPopup.editor

        function onEstimated(bytes: real, error: string) {
            exportPopup.estimate = bytes;
        }
    }

    ColumnLayout {
        spacing: 10

        Label {
            text: qsTr("Export")
            font.bold: true
        }
        GridLayout {
            columns: 2
            columnSpacing: 10
            rowSpacing: 8

            Label {
                text: qsTr("Format")
            }
            ComboBox {
                id: formatBox

                Layout.preferredWidth: 220
                focusPolicy: Qt.NoFocus
                model: exportPopup.formats.map(format => format.title)
            }
            Label {
                text: qsTr("Quality")
                visible: exportPopup.format.lossy
            }
            RowLayout {
                visible: exportPopup.format.lossy

                Slider {
                    id: quality

                    Layout.fillWidth: true
                    from: 10
                    to: 100
                    stepSize: 1
                    value: 85
                    onMoved: exportPopup.remeasure()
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
                visible: !exportPopup.format.icon
            }
            ComboBox {
                id: scaleBox

                Layout.preferredWidth: 220
                visible: !exportPopup.format.icon
                focusPolicy: Qt.NoFocus
                model: exportPopup.scales.map(scale => qsTr("%1% (%2 × %3)").arg(Math.round(scale * 100)).arg(Math.max(1, Math.round(exportPopup.editor.size.width * scale))).arg(Math.max(1, Math.round(exportPopup.editor.size.height * scale))))
            }
        }
        Label {
            Layout.maximumWidth: 300
            wrapMode: Text.Wrap
            color: SystemColors.secondaryLabel
            text: exportPopup.format.icon ? qsTr("Every size from 16 to %1 pixels, square: transparent around a wide image.").arg(exportPopup.format.suffix === "icns" ? 1024 : 256) : exportPopup.estimate >= 0 ? qsTr("About %1. Metadata (camera, place) is not written.").arg(exportPopup.sizeText(exportPopup.estimate)) : qsTr("Measuring…")
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 6

            Button {
                text: qsTr("Cancel")
                onClicked: exportPopup.close()
            }
            Button {
                text: qsTr("Export…")
                highlighted: true
                onClicked: {
                    exportPopup.close();
                    fileDialog.open();
                }
            }
        }
    }

    FileDialog {
        id: fileDialog

        title: qsTr("Export Image")
        fileMode: FileDialog.SaveFile
        defaultSuffix: exportPopup.format.suffix
        nameFilters: [qsTr("%1 (*.%2)").arg(exportPopup.format.title).arg(exportPopup.format.suffix)]
        onAccepted: exportPopup.editor.exportTo(selectedFile, Math.round(quality.value), exportPopup.outputScale)
    }
}
