pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Rask.Controls
import Rask.Platform

// Above an SVG's preview: what is chosen, the image's size, arranging
// (order, group, flip, align, combine), the view (backgrounds, grid,
// rulers), the document (canvas, clean-up), export and the zoom.
Rectangle {
    id: bar

    required property SvgViewer viewer
    required property SvgModel svg

    readonly property bool chosen: svg.selection.length > 0

    height: 34
    color: Qt.alpha(SystemColors.label, 0.03)

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: Qt.alpha(SystemColors.label, 0.1)
    }

    // A button opening a native menu under it.
    component MenuButton: BarButton {
        id: menuButton

        required property Menu menu

        onClicked: menu.popup(menuButton, 0, menuButton.height)
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 8
        spacing: 2

        Label {
            Layout.fillWidth: true
            elide: Text.ElideRight
            color: bar.chosen ? SystemColors.label : SystemColors.secondaryLabel
            text: bar.chosen ? bar.svg.selectedName : qsTr("Click to choose, drag to move or sweep; R, O, L, T draw")
        }
        Label {
            Layout.rightMargin: 6
            color: SystemColors.secondaryLabel
            font.features: {
                "tnum": 1
            }
            text: bar.svg.ready ? qsTr("%1 × %2  ·  SVG").arg(Math.round(bar.svg.imageSize.width)).arg(Math.round(bar.svg.imageSize.height)) : ""
        }
        BarButton {
            icon.name: "exclamationmark.triangle"
            visible: bar.svg.warnings.length > 0
            toolTip: qsTr("Qt's renderer leaves out:\n%1").arg(bar.svg.warnings.join("\n"))
            onClicked: bar.viewer.systemDrawing = !bar.viewer.systemDrawing
        }
        BarSeparator {
            Layout.leftMargin: 4
            Layout.rightMargin: 4
        }
        MenuButton {
            icon.name: "square.3.layers.3d"
            toolTip: qsTr("Arrange")
            enabled: bar.chosen
            menu: arrangeMenu
        }
        MenuButton {
            icon.name: "align.horizontal.center"
            toolTip: qsTr("Align and Distribute")
            enabled: bar.chosen
            menu: alignMenu
        }
        MenuButton {
            icon.name: "square.on.circle"
            toolTip: qsTr("Combine Shapes")
            enabled: bar.chosen
            menu: shapeMenu
        }
        BarSeparator {
            Layout.leftMargin: 4
            Layout.rightMargin: 4
        }
        MenuButton {
            icon.name: "eye"
            toolTip: qsTr("View")
            menu: viewMenu
        }
        MenuButton {
            icon.name: "doc.badge.gearshape"
            toolTip: qsTr("Document")
            menu: documentMenu
        }
        MenuButton {
            icon.name: "square.and.arrow.up"
            toolTip: qsTr("Export and Copy")
            menu: exportMenu
        }
        BarSeparator {
            Layout.leftMargin: 4
            Layout.rightMargin: 4
        }
        BarButton {
            icon.name: "minus.magnifyingglass"
            toolTip: qsTr("Smaller")
            onClicked: bar.viewer.zoomBy(-1)
        }
        Label {
            Layout.preferredWidth: 46
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("%1%").arg(Math.round(bar.viewer.shownZoom * 100))
            font.features: {
                "tnum": 1
            }

            TapHandler {
                onTapped: bar.viewer.zoomBy(0)
            }
        }
        BarButton {
            icon.name: "plus.magnifyingglass"
            toolTip: qsTr("Bigger")
            onClicked: bar.viewer.zoomBy(1)
        }
        BarButton {
            icon.name: "arrow.up.left.and.down.right.magnifyingglass"
            toolTip: qsTr("Fit")
            checkable: true
            checked: bar.viewer.fitting
            onClicked: bar.viewer.fit()
        }
        BarButton {
            icon.name: "sidebar.right"
            toolTip: bar.viewer.inspecting ? qsTr("Hide Inspector") : qsTr("Show Inspector")
            checkable: true
            checked: bar.viewer.inspecting
            onClicked: bar.viewer.inspecting = !bar.viewer.inspecting
        }
    }

    Menu {
        id: arrangeMenu

        popupType: Popup.Native

        MenuItem {
            text: qsTr("Bring to Front  ⇧⌘]")
            onTriggered: bar.svg.reorder(1000)
        }
        MenuItem {
            text: qsTr("Bring Forward  ⌘]")
            onTriggered: bar.svg.reorder(1)
        }
        MenuItem {
            text: qsTr("Send Backward  ⌘[")
            onTriggered: bar.svg.reorder(-1)
        }
        MenuItem {
            text: qsTr("Send to Back  ⇧⌘[")
            onTriggered: bar.svg.reorder(-1000)
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("Group  ⌘G")
            enabled: bar.svg.canGroup
            onTriggered: bar.svg.group()
        }
        MenuItem {
            text: qsTr("Ungroup  ⇧⌘G")
            enabled: bar.svg.canUngroup
            onTriggered: bar.svg.ungroup()
        }
        MenuItem {
            text: qsTr("Duplicate  ⌘D")
            onTriggered: bar.svg.duplicate()
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("Flip Horizontally  ⇧H")
            onTriggered: bar.svg.flip(true)
        }
        MenuItem {
            text: qsTr("Flip Vertically  ⇧V")
            onTriggered: bar.svg.flip(false)
        }
        MenuItem {
            text: qsTr("Apply Transform")
            enabled: bar.svg.selection.length === 1
            onTriggered: bar.svg.applyTransform()
        }
    }

    Menu {
        id: alignMenu

        popupType: Popup.Native

        Repeater {
            model: [
                {
                    edge: "left",
                    text: qsTr("Align Left Edges")
                },
                {
                    edge: "center",
                    text: qsTr("Align Horizontal Centers")
                },
                {
                    edge: "right",
                    text: qsTr("Align Right Edges")
                },
                {
                    edge: "top",
                    text: qsTr("Align Top Edges")
                },
                {
                    edge: "middle",
                    text: qsTr("Align Vertical Centers")
                },
                {
                    edge: "bottom",
                    text: qsTr("Align Bottom Edges")
                }
            ]

            delegate: MenuItem {
                required property var modelData

                text: modelData.text
                onTriggered: bar.svg.align(modelData.edge)
            }
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("Distribute Horizontally")
            enabled: bar.svg.selection.length >= 3
            onTriggered: bar.svg.distribute(true)
        }
        MenuItem {
            text: qsTr("Distribute Vertically")
            enabled: bar.svg.selection.length >= 3
            onTriggered: bar.svg.distribute(false)
        }
    }

    Menu {
        id: shapeMenu

        popupType: Popup.Native

        Repeater {
            model: [
                {
                    how: "union",
                    text: qsTr("Unite")
                },
                {
                    how: "subtract",
                    text: qsTr("Subtract Front from Back")
                },
                {
                    how: "intersect",
                    text: qsTr("Intersect")
                },
                {
                    how: "exclude",
                    text: qsTr("Exclude Overlap")
                }
            ]

            delegate: MenuItem {
                required property var modelData

                text: modelData.text
                enabled: bar.svg.canCombine
                onTriggered: bar.svg.combine(modelData.how)
            }
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("Convert to Path")
            enabled: bar.svg.selection.length === 1 && !bar.svg.isPath
            onTriggered: bar.svg.convertToPath()
        }
        MenuItem {
            text: qsTr("Outline Stroke")
            enabled: bar.svg.selection.length === 1
            onTriggered: bar.svg.strokeToPath()
        }
    }

    Menu {
        id: viewMenu

        popupType: Popup.Native

        Repeater {
            model: [
                {
                    key: "checker",
                    text: qsTr("Checkerboard")
                },
                {
                    key: "white",
                    text: qsTr("White")
                },
                {
                    key: "black",
                    text: qsTr("Black")
                },
                {
                    key: "window",
                    text: qsTr("Window Color")
                },
                {
                    key: "none",
                    text: qsTr("No Background")
                }
            ]

            delegate: MenuItem {
                required property var modelData

                text: modelData.text
                checkable: true
                checked: bar.viewer.background === modelData.key
                onTriggered: bar.viewer.background = modelData.key
            }
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("Pixel Grid (from 800%)")
            checkable: true
            checked: bar.viewer.grid
            onTriggered: bar.viewer.grid = !bar.viewer.grid
        }
        MenuItem {
            text: qsTr("Snap to Shapes and Pixels")
            checkable: true
            checked: bar.viewer.snapping
            onTriggered: bar.viewer.snapping = !bar.viewer.snapping
        }
        MenuItem {
            text: qsTr("Rulers")
            checkable: true
            checked: bar.viewer.rulers
            onTriggered: bar.viewer.rulers = !bar.viewer.rulers
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("Draw with macOS")
            checkable: true
            checked: bar.viewer.systemDrawing
            onTriggered: bar.viewer.systemDrawing = !bar.viewer.systemDrawing
        }
    }

    Menu {
        id: documentMenu

        popupType: Popup.Native

        MenuItem {
            text: qsTr("Canvas Size…")
            onTriggered: bar.viewer.showSheet("canvas")
        }
        MenuItem {
            text: qsTr("Fit Canvas to Content")
            onTriggered: bar.svg.fitToContent()
        }
        MenuItem {
            text: qsTr("Center Content")
            onTriggered: bar.svg.centerContent()
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("Make Monochrome (currentColor)")
            enabled: bar.svg.colors.length > 0
            onTriggered: bar.svg.makeMonochrome()
        }
        MenuItem {
            text: qsTr("Title and Description…")
            onTriggered: bar.viewer.showSheet("document")
        }
        MenuItem {
            text: qsTr("Optimize…")
            onTriggered: bar.viewer.showSheet("optimize")
        }
    }

    Menu {
        id: exportMenu

        popupType: Popup.Native

        Repeater {
            model: [1, 2, 3]

            delegate: MenuItem {
                required property int modelData

                text: qsTr("PNG at %1× (%2 × %3)…").arg(modelData).arg(Math.round(bar.svg.imageSize.width * modelData)).arg(Math.round(bar.svg.imageSize.height * modelData))
                onTriggered: bar.viewer.exportAs(modelData)
            }
        }
        MenuItem {
            text: qsTr("PNG at 1×, 2× and 3×…")
            onTriggered: bar.viewer.exportAs("sizes")
        }
        MenuItem {
            text: qsTr("ICNS…")
            onTriggered: bar.viewer.exportAs("icns")
        }
        MenuSeparator {}
        MenuItem {
            text: qsTr("Copy as PNG")
            onTriggered: bar.svg.copyAs("png")
        }
        MenuItem {
            text: qsTr("Copy as SVG")
            onTriggered: bar.svg.copyAs("svg")
        }
        MenuItem {
            text: qsTr("Copy as Data URI")
            onTriggered: bar.svg.copyAs("uri")
        }
    }
}
