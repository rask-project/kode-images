pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls

// A right click on the drawing or a layer: what can be done to the elements chosen.
Menu {
    id: contextMenu

    required property SvgModel svg
    // The viewer's: a text typed in place.
    signal editTextRequested

    readonly property bool chosen: svg.selection.length > 0

    popupType: Popup.Native

    MenuItem {
        text: qsTr("Edit Text")
        enabled: contextMenu.svg.hasContent
        onTriggered: contextMenu.editTextRequested()
    }
    MenuItem {
        text: qsTr("Edit Points")
        enabled: contextMenu.svg.isPath
        onTriggered: contextMenu.svg.editingPath = true
    }
    MenuSeparator {}
    MenuItem {
        text: qsTr("Cut  ⌘X")
        enabled: contextMenu.chosen
        onTriggered: contextMenu.svg.cut()
    }
    MenuItem {
        text: qsTr("Copy  ⌘C")
        enabled: contextMenu.chosen
        onTriggered: contextMenu.svg.copy()
    }
    MenuItem {
        text: qsTr("Paste  ⌘V")
        onTriggered: contextMenu.svg.paste()
    }
    MenuItem {
        text: qsTr("Duplicate  ⌘D")
        enabled: contextMenu.chosen
        onTriggered: contextMenu.svg.duplicate()
    }
    MenuItem {
        text: qsTr("Delete  ⌫")
        enabled: contextMenu.chosen
        onTriggered: contextMenu.svg.removeSelected()
    }
    MenuSeparator {}
    MenuItem {
        text: qsTr("Bring to Front  ⇧⌘]")
        enabled: contextMenu.chosen
        onTriggered: contextMenu.svg.reorder(1000)
    }
    MenuItem {
        text: qsTr("Bring Forward  ⌘]")
        enabled: contextMenu.chosen
        onTriggered: contextMenu.svg.reorder(1)
    }
    MenuItem {
        text: qsTr("Send Backward  ⌘[")
        enabled: contextMenu.chosen
        onTriggered: contextMenu.svg.reorder(-1)
    }
    MenuItem {
        text: qsTr("Send to Back  ⇧⌘[")
        enabled: contextMenu.chosen
        onTriggered: contextMenu.svg.reorder(-1000)
    }
    MenuSeparator {}
    MenuItem {
        text: qsTr("Group  ⌘G")
        enabled: contextMenu.svg.canGroup
        onTriggered: contextMenu.svg.group()
    }
    MenuItem {
        text: qsTr("Ungroup  ⇧⌘G")
        enabled: contextMenu.svg.canUngroup
        onTriggered: contextMenu.svg.ungroup()
    }
    MenuItem {
        text: qsTr("Choose Its Group")
        enabled: contextMenu.chosen
        onTriggered: contextMenu.svg.selectParent()
    }
    MenuSeparator {}
    MenuItem {
        text: qsTr("Flip Horizontally  ⇧H")
        enabled: contextMenu.chosen
        onTriggered: contextMenu.svg.flip(true)
    }
    MenuItem {
        text: qsTr("Flip Vertically  ⇧V")
        enabled: contextMenu.chosen
        onTriggered: contextMenu.svg.flip(false)
    }
    MenuSeparator {}
    MenuItem {
        text: qsTr("Choose All with This Fill")
        enabled: contextMenu.svg.colorOf(contextMenu.svg.fill).valid
        onTriggered: contextMenu.svg.chooseSame("fill")
    }
    MenuItem {
        text: qsTr("Choose All with This Stroke")
        enabled: contextMenu.svg.colorOf(contextMenu.svg.stroke).valid
        onTriggered: contextMenu.svg.chooseSame("stroke")
    }
    MenuSeparator {}
    MenuItem {
        text: qsTr("Convert to Path")
        enabled: contextMenu.svg.selection.length === 1 && !contextMenu.svg.isPath
        onTriggered: contextMenu.svg.convertToPath()
    }
    MenuItem {
        text: qsTr("Outline Stroke")
        enabled: contextMenu.svg.selection.length === 1
        onTriggered: contextMenu.svg.strokeToPath()
    }
    MenuItem {
        text: qsTr("Apply Transform")
        enabled: contextMenu.svg.selection.length === 1
        onTriggered: contextMenu.svg.applyTransform()
    }
    MenuItem {
        text: qsTr("Hide While Looking")
        enabled: contextMenu.svg.selection.length === 1
        onTriggered: contextMenu.svg.toggleHidden(contextMenu.svg.selected)
    }
}
