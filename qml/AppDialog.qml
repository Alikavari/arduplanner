import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Popup items are reparented into the overlay. Give them an explicit theme
// rather than relying on the platform or the palette of the page behind them.
Dialog {
    id: dialog
    modal: true
    focus: true
    padding: 14
    spacing: 10
    closePolicy: Popup.CloseOnEscape
    property string primaryText: ""
    property string secondaryText: "Cancel"
    property bool primaryEnabled: true
    property alias secondaryButton: secondary
    property alias primaryButton: primary
    property var primaryAction: function() { dialog.accept() }
    property var secondaryAction: function() { dialog.reject() }
    palette.window: Theme.panel
    palette.windowText: Theme.foreground
    palette.base: Theme.base
    palette.alternateBase: Theme.alternate
    palette.text: Theme.foreground
    palette.button: Theme.button
    palette.buttonText: Theme.foreground
    palette.light: Theme.light
    palette.midlight: Theme.midlight
    palette.mid: Theme.mid
    palette.dark: Theme.outline
    palette.shadow: Theme.shadow
    palette.highlight: Theme.highlight
    palette.highlightedText: "#ffffff"
    palette.placeholderText: Theme.muted
    palette.toolTipBase: Theme.base
    palette.toolTipText: Theme.foreground
    background: Rectangle { color: Theme.panel; border.color: Theme.outline; radius: 5 }
    header: Label {
        text: dialog.title
        color: Theme.foreground
        padding: 14
        font.bold: true
        font.pixelSize: 18
        wrapMode: Text.WordWrap
    }
    footer: Control {
        padding: 14
        implicitHeight: contentItem.implicitHeight + topPadding + bottomPadding
        implicitWidth: contentItem.implicitWidth + leftPadding + rightPadding
        contentItem: RowLayout {
            spacing: 10
            AppDialogButton {
                id: secondary
                objectName: "dialogSecondary"
                visible: dialog.secondaryText.length > 0
                text: dialog.secondaryText
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.minimumWidth: 0
                Layout.preferredHeight: 44
                onClicked: dialog.secondaryAction()
            }
            AppDialogButton {
                id: primary
                objectName: "dialogPrimary"
                visible: dialog.primaryText.length > 0
                text: dialog.primaryText
                highlighted: true
                enabled: dialog.primaryEnabled
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.minimumWidth: 0
                Layout.preferredHeight: 44
                onClicked: dialog.primaryAction()
            }
        }
    }
}
