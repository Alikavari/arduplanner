import QtQuick
import QtQuick.Controls

TextField {
    id: field
    implicitHeight: 36
    color: enabled ? Theme.foreground : Theme.muted
    placeholderTextColor: Theme.muted
    selectionColor: Theme.highlight
    selectedTextColor: "#ffffff"
    background: Rectangle {
        radius: 3
        color: field.enabled ? Theme.base : Theme.row
        border.color: field.activeFocus ? Theme.accent : Theme.outline
        border.width: field.activeFocus ? 2 : 1
    }
}
