import QtQuick
import QtQuick.Controls

Button {
    id: button
    implicitHeight: 44
    padding: 8
    font.bold: true
    background: Rectangle {
        radius: 4
        color: !button.enabled ? Theme.button : button.highlighted ? (button.down ? "#d96a30" : Theme.accent) : button.down ? Theme.midlight : button.hovered ? Theme.light : Theme.button
        border.color: button.activeFocus ? Theme.accent : Theme.outline
        border.width: button.activeFocus ? 2 : 1
    }
    contentItem: Text {
        text: button.text
        font: button.font
        color: !button.enabled ? Theme.muted : button.highlighted ? Theme.ink : Theme.foreground
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText
    }
}
