import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import Logos.Theme
import Logos.Controls

// Why listeners can't find the station while this Basecamp has no messaging (RLN) membership, and
// the way to fix it: open the RLN Membership app, which shows why and what to do. Opened from the
// header's "No RLN" chip; never on its own. Same shape as the LEZ app's NodeOfflineDialog.
LogosDialog {
    id: root

    signal openRlnAppRequested()

    // Text never wider than 400, nor than the app leaves on a phone (where the dialog is a
    // bottom sheet as wide as the content asks for).
    readonly property bool compact: parent ? parent.width < 480 : false
    readonly property real maxTextWidth: Math.min(400, (parent ? parent.width : 440) - 4 * Theme.spacing.large)

    modal: true
    dim: true
    padding: Theme.spacing.large
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    anchors.centerIn: parent

    contentItem: ColumnLayout {
        spacing: Theme.spacing.large

        LogosText {
            objectName: "rlnMissingTitle"
            Layout.fillWidth: true
            Layout.maximumWidth: root.maxTextWidth
            wrapMode: Text.WordWrap
            text: qsTr("No messaging membership")
            font.pixelSize: Theme.typography.titleText
            font.weight: Theme.typography.weightBold
            color: Theme.palette.text
        }

        LogosText {
            Layout.fillWidth: true
            Layout.maximumWidth: root.maxTextWidth
            wrapMode: Text.WordWrap
            color: Theme.palette.textSecondary
            text: qsTr("Listeners find your station through Logos Messaging, and sending there needs an RLN "
                       + "membership. This Basecamp doesn't have one yet, so your station can stream but "
                       + "listeners on other nodes can't find it. The RLN Membership app shows why and what to do.")
        }

        LogosText {
            Layout.fillWidth: true
            Layout.maximumWidth: root.maxTextWidth
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.typography.secondaryText
            color: Theme.palette.textSubtle
            text: qsTr("Your stream keeps running; only finding it on other nodes waits for this.")
        }

        LogosText {
            Layout.fillWidth: true
            Layout.maximumWidth: root.maxTextWidth
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.typography.secondaryText
            color: Theme.palette.textSubtle
            text: qsTr("Not installed? Basecamp offers to install it from the apps catalog at apps.alisher.xyz.")
        }

        // Side by side, right-aligned; on a phone stacked full width, the main action last.
        GridLayout {
            Layout.topMargin: Theme.spacing.medium
            Layout.fillWidth: true
            Layout.maximumWidth: root.compact ? root.maxTextWidth : Number.POSITIVE_INFINITY
            columns: root.compact ? 1 : 3
            columnSpacing: Theme.spacing.medium
            rowSpacing: Theme.spacing.small
            Item { Layout.fillWidth: true; visible: !root.compact }
            LogosButton {
                objectName: "rlnMissingNotNow"
                Layout.fillWidth: root.compact
                text: qsTr("Not now")
                onClicked: root.close()
            }
            LogosButton {
                objectName: "rlnMissingOpenRlnApp"
                Layout.fillWidth: root.compact
                text: qsTr("Open RLN Membership")
                variant: LogosButton.Variant.Primary
                onClicked: {
                    root.openRlnAppRequested()
                    root.close()
                }
            }
        }
    }
}
