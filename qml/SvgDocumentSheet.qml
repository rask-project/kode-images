pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Rask.Controls
import Rask.Platform

// The document's title and description: what screen readers say of it.
Sheet {
    id: documentSheet

    required property SvgModel svg

    maximumWidth: 480
    onOpened: {
        titleField.text = svg.title;
        descriptionArea.text = svg.description;
    }

    contentItem: ColumnLayout {
        spacing: 12

        Label {
            text: qsTr("Title and Description")
            font.bold: true
            color: SystemColors.label
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: qsTr("Read by screen readers and shown as a tooltip by browsers.")
            color: SystemColors.secondaryLabel
        }
        FilledTextField {
            id: titleField

            Layout.fillWidth: true
            placeholderText: qsTr("Title")
        }
        TextArea {
            id: descriptionArea

            Layout.fillWidth: true
            Layout.preferredHeight: 80
            placeholderText: qsTr("Description")
            wrapMode: TextEdit.Wrap
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Item {
                Layout.fillWidth: true
            }
            Button {
                text: qsTr("Cancel")
                onClicked: documentSheet.close()
            }
            Button {
                text: qsTr("Change")
                highlighted: true
                onClicked: {
                    if (titleField.text !== documentSheet.svg.title)
                        documentSheet.svg.setTitle(titleField.text);
                    if (descriptionArea.text !== documentSheet.svg.description)
                        documentSheet.svg.setDescription(descriptionArea.text);
                    documentSheet.close();
                }
            }
        }
    }
}
