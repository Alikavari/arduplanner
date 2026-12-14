import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Popup {
    id: finder
    objectName: "pageFinder"
    signal selected(string page, string tab)
    modal: true
    focus: true
    anchors.centerIn: parent
    width: Math.min(parent.width - 48, 500)
    height: Math.min(parent.height - 32, 446)
    padding: 16
    background: Rectangle { radius: 14; color: Theme.panel; border.color: Theme.focus }
    readonly property var entries: [
        ["Flight overview", "DATA", "Quick", "Alt+1", "hud map battery"],
        ["Messages", "DATA", "Messages", "", "warnings log errors"],
        ["Gauges", "DATA", "Gauges", "", "instruments"],
        ["Telemetry status", "DATA", "Status", "", "sensors mavlink"],
        ["Mission plan", "PLAN", "", "Alt+2", "waypoints"],
        ["Vehicle setup", "SETUP", "", "Alt+3", "calibration compass"],
        ["Parameters", "CONFIG", "", "Alt+4", "config settings"],
        ["File manager", "MAVFTP", "", "Ctrl+Shift+F", "terminal files"]
    ]
    readonly property var matches: entries.filter(function(entry) {
        return entry.join(" ").toLowerCase().indexOf(query.text.trim().toLowerCase()) >= 0
    })
    property alias searchText: query.text
    onMatchesChanged: results.currentIndex = matches.length ? 0 : -1
    onOpened: {
        query.clear()
        results.currentIndex = 0
        query.forceActiveFocus()
    }
    function choose(index) {
        if (index < 0 || index >= matches.length) return
        const entry = matches[index]
        close()
        selected(entry[1], entry[2])
    }
    contentItem: ColumnLayout {
        spacing: 10
        AppTextField {
            id: query
            objectName: "pageQuery"
            Layout.fillWidth: true
            placeholderText: "Find a page or tool…"
            Accessible.name: placeholderText
            Keys.onDownPressed: results.incrementCurrentIndex()
            Keys.onUpPressed: results.decrementCurrentIndex()
            onAccepted: finder.choose(results.currentIndex)
        }
        ListView {
            id: results
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: finder.matches
            spacing: 3
            keyNavigationWraps: true
            delegate: ItemDelegate {
                id: option
                required property int index
                required property var modelData
                width: ListView.view.width
                height: 39
                focusPolicy: Qt.NoFocus
                Accessible.name: modelData[0]
                onClicked: finder.choose(index)
                background: Rectangle {
                    radius: 7
                    color: option.ListView.isCurrentItem ? Theme.selection : option.hovered ? Theme.button : "transparent"
                }
                contentItem: RowLayout {
                    Text { text: option.modelData[0]; color: Theme.foreground; font.pixelSize: 14; Layout.fillWidth: true }
                    Text { text: option.modelData[3]; color: Theme.muted; font.pixelSize: 12 }
                }
            }
            Label { anchors.centerIn: parent; visible: !results.count; text: "No matching pages" }
        }
        Label { text: "↑ ↓   Navigate      Enter   Open      Esc   Close"; color: Theme.muted; font.pixelSize: 12 }
    }
}
