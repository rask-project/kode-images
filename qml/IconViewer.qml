pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import Kode.Sdk
import Rask.Controls
import Rask.Platform

// An Icon Composer document (.icon) in a split: drawn by Apple's renderer
// (Xcode's Icon Composer) in each appearance and platform, one or all six;
// beside it its background, groups and layers to change (Kode's Undo and
// Save: icon.json), a layer's image edited in Kode and drawn again once
// saved, a PNG exported.
FocusScope {
    id: root

    // Kode's: the package, and its saving and undo.
    property ViewerRef viewer
    property int rendition: 0
    property bool all: false
    property bool inspecting: true

    readonly property list<string> renditions: ["Default", "Dark", "ClearLight", "ClearDark", "TintedLight", "TintedDark"]
    readonly property list<string> titles: [qsTr("Default"), qsTr("Dark"), qsTr("Clear Light"), qsTr("Clear Dark"), qsTr("Tinted Light"), qsTr("Tinted Dark")]

    function dark(index: int): bool {
        return index % 2 === 1;
    }

    focus: true

    IconEditor {
        id: iconEditor

        url: root.viewer ? root.viewer.url : ""
        wanted: root.all ? root.renditions : [root.renditions[root.rendition]]
        onSaved: error => {
            if (root.viewer)
                root.viewer.saveFinished(error);
        }
        onExported: error => notice.text = error !== "" ? error : qsTr("Exported.")
    }

    Binding {
        target: root.viewer
        property: "modified"
        value: iconEditor.modified
        when: root.viewer !== null
    }
    Binding {
        target: root.viewer
        property: "canUndo"
        value: iconEditor.canUndo
        when: root.viewer !== null
    }
    Binding {
        target: root.viewer
        property: "canRedo"
        value: iconEditor.canRedo
        when: root.viewer !== null
    }
    Connections {
        target: root.viewer

        function onSaveRequested() {
            iconEditor.save();
        }
        function onUndoRequested() {
            iconEditor.undo();
        }
        function onRedoRequested() {
            iconEditor.redo();
        }
    }
    // A layer's image saved in Kode: drawn again.
    Connections {
        target: Workspace

        function onDocumentSaved(document: DocumentRef) {
            if (document.url.toString().startsWith(iconEditor.url.toString() + "/"))
                iconEditor.reloadAssets();
        }
    }

    // The appearance and platform; then export and the inspector.
    Rectangle {
        id: bar

        anchors.left: parent.left
        anchors.right: parent.right
        height: Math.max(34, row.implicitHeight + 6)
        color: Qt.alpha(SystemColors.label, 0.03)

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Qt.alpha(SystemColors.label, 0.1)
        }

        Flow {
            id: row

            x: 8
            y: 3
            width: parent.width - 16
            spacing: 6

            SegmentedControl {
                enabled: !root.all
                segments: root.titles
                icons: ["sun.max", "moon", "drop", "drop.fill", "paintpalette", "paintpalette.fill"]
                currentIndex: root.all ? -1 : root.rendition
                onActivated: index => root.rendition = index
            }
            BarButton {
                icon.name: "square.grid.3x2"
                toolTip: qsTr("Every Appearance")
                checkable: true
                checked: root.all
                onClicked: root.all = !root.all
            }
            ComboBox {
                implicitWidth: 110
                focusPolicy: Qt.NoFocus
                model: ["macOS", "iOS", "watchOS"]
                currentIndex: Math.max(0, model.indexOf(iconEditor.platform))
                onActivated: index => iconEditor.platform = model[index]
            }
            BarButton {
                icon.name: "square.and.arrow.up"
                toolTip: qsTr("Export PNG…")
                available: iconEditor.status === IconEditor.Ready
                onClicked: {
                    if (iconEditor.status === IconEditor.Ready)
                        exportMenu.popup();
                }
            }
            BarButton {
                icon.name: "sidebar.right"
                toolTip: root.inspecting ? qsTr("Hide Inspector") : qsTr("Show Inspector")
                checkable: true
                checked: root.inspecting
                onClicked: root.inspecting = !root.inspecting
            }
        }
    }

    // One appearance filling the room, or the six in a grid, each on a backdrop of its kind.
    Item {
        id: stage

        anchors.top: bar.bottom
        anchors.left: parent.left
        anchors.right: inspector.visible ? inspector.left : parent.right
        anchors.bottom: approximation.visible ? approximation.top : parent.bottom
        visible: iconEditor.status === IconEditor.Ready || iconEditor.status === IconEditor.Loading && Object.keys(iconEditor.previews).length > 0

        Image {
            readonly property real side: Math.min(512, stage.width - 48, stage.height - 48)

            anchors.centerIn: parent
            width: side
            height: side
            visible: !root.all
            source: iconEditor.previews[root.renditions[root.rendition]] ?? ""
            fillMode: Image.PreserveAspectFit
            smooth: true
            mipmap: true
            cache: false
            asynchronous: true
        }

        GridLayout {
            anchors.centerIn: parent
            visible: root.all
            columns: stage.width > stage.height * 1.2 ? 3 : 2
            columnSpacing: 12
            rowSpacing: 12

            Repeater {
                model: root.all ? root.renditions : []

                delegate: Rectangle {
                    id: tile

                    required property string modelData
                    required property int index
                    readonly property real side: Math.max(64, Math.min(220, (stage.width - 60) / (stage.width > stage.height * 1.2 ? 3 : 2) - 12, (stage.height - 60) / (stage.width > stage.height * 1.2 ? 2 : 3) - 36))

                    implicitWidth: side + 24
                    implicitHeight: side + 44
                    radius: 10
                    color: root.dark(index) ? "#1c1c1e" : "#f2f2f7"
                    border.color: Qt.alpha(SystemColors.label, 0.12)

                    Image {
                        x: 12
                        y: 12
                        width: tile.side
                        height: tile.side
                        source: iconEditor.previews[tile.modelData] ?? ""
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        mipmap: true
                        cache: false
                        asynchronous: true
                    }
                    Label {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 8
                        text: root.titles[tile.index]
                        color: root.dark(tile.index) ? "#ebebf5" : "#3c3c43"
                        font.pointSize: 11
                    }
                }
            }
        }
    }

    Label {
        id: approximation

        anchors.left: stage.left
        anchors.right: stage.right
        anchors.bottom: parent.bottom
        padding: 10
        visible: iconEditor.status === IconEditor.Ready && !iconEditor.exact
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
        text: qsTr("An approximation: Apple's renderer comes with Xcode (Icon Composer). Without it, no Liquid Glass, shadows or appearances.")
        color: SystemColors.secondaryLabel
        font.pointSize: 11
    }

    IconInspector {
        id: inspector

        anchors.top: bar.bottom
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: 260
        visible: root.inspecting && iconEditor.status !== IconEditor.Failed && iconEditor.status !== IconEditor.Empty
        icon: iconEditor
        onColorRequested: from => {
            colorDialog.selectedColor = from;
            colorDialog.open();
        }
        onImageRequested: image => Workspace.open(iconEditor.assetUrl(image))
    }

    BusyIndicator {
        anchors.centerIn: stage
        running: iconEditor.status === IconEditor.Loading && Object.keys(iconEditor.previews).length === 0
        visible: running
    }
    Label {
        anchors.centerIn: stage
        width: Math.min(implicitWidth, stage.width - 48)
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
        visible: iconEditor.status === IconEditor.Failed
        text: qsTr("“%1” cannot be shown: %2").arg(iconEditor.url.toString().split("/").pop()).arg(iconEditor.error)
        color: SystemColors.secondaryLabel
    }
    Rectangle {
        anchors.horizontalCenter: stage.horizontalCenter
        anchors.bottom: stage.bottom
        anchors.bottomMargin: 14
        width: notice.implicitWidth + 24
        height: notice.implicitHeight + 10
        radius: height / 2
        color: Appearance.dark ? Qt.rgba(0.17, 0.17, 0.17, 0.92) : Qt.rgba(0.96, 0.96, 0.96, 0.92)
        border.color: Qt.alpha(SystemColors.label, 0.12)
        visible: notice.text !== ""

        Label {
            id: notice

            anchors.centerIn: parent
            color: SystemColors.label
        }
        Timer {
            running: notice.text !== ""
            interval: 3000
            onTriggered: notice.text = ""
        }
    }

    ColorDialog {
        id: colorDialog

        title: qsTr("Background")
        onAccepted: iconEditor.setFill(iconEditor.fillKind !== "" ? iconEditor.fillKind : "automatic-gradient", selectedColor)
    }

    Menu {
        id: exportMenu

        popupType: Popup.Native

        Repeater {
            model: [1024, 512, 256, 128]

            delegate: MenuItem {
                required property int modelData

                text: qsTr("%1: %2 × %2…").arg(root.titles[root.rendition]).arg(modelData)
                onTriggered: {
                    exportDialog.size = modelData;
                    exportDialog.open();
                }
            }
        }
    }
    FileDialog {
        id: exportDialog

        property int size: 1024

        title: qsTr("Export PNG")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "png"
        nameFilters: [qsTr("PNG (*.png)")]
        onAccepted: iconEditor.exportPng(selectedFile, root.renditions[root.rendition], size)
    }
}
