import QtQuick
import QtQuick.Controls
import "../qml" as App

ApplicationWindow {
    id: window
    visible: true
    width: 640
    height: 480
    property int phase: 0
    property bool failed: false
    function check(condition, description) {
        if (!condition) { console.error(description); failed = true; Qt.exit(1) }
        return condition
    }
    QtObject {
        id: mock
        property bool connected: false
        property bool blocked: false
        property int requests: 0
        property QtObject parameters: QtObject {
            property bool busy: false
            property bool complete: false
        }
        readonly property bool canRefreshParameters: connected && !blocked && !parameters.busy
        function refreshParameters() { ++requests; parameters.busy = true }
    }
    App.ParameterAutoRead { id: reader; backend: mock }
    property string destination: ""
    App.PageFinder {
        id: finder
        onSelected: function(page, tab) { window.destination = page + "/" + tab }
    }
    App.AppDialog {
        id: dialog
        width: 420
        anchors.centerIn: parent
        title: "Edit EK3_SRC2_POSXY"
        primaryText: "Stage value"
        contentItem: App.AppTextField { text: "0" }
    }
    Timer {
        interval: 250
        running: !window.failed
        repeat: true
        onTriggered: {
            switch (window.phase++) {
            case 0:
                reader.demandKey = "SETUP/Compass"
                mock.connected = true
                mock.blocked = true
                break
            case 1:
                if (!window.check(mock.requests === 0, "Busy transfer must defer auto-read")) return
                mock.blocked = false
                break
            case 2:
                if (!window.check(mock.requests === 1, "Compass should request parameters automatically")) return
                mock.parameters.busy = false // simulate failure or cancellation
                break
            case 3:
                if (!window.check(mock.requests === 1, "Failed read must not loop")) return
                reader.demandKey = "SETUP/Radio Calibration"
                break
            case 4:
                if (!window.check(mock.requests === 2, "New parameter page should retry")) return
                mock.parameters.complete = true
                mock.parameters.busy = false
                reader.demandKey = "CONFIG"
                break
            case 5:
                if (!window.check(mock.requests === 2, "Complete snapshot should be reused")) return
                mock.connected = false
                mock.parameters.complete = false
                break
            case 6:
                mock.connected = true
                break
            case 7:
                if (!window.check(mock.requests === 3, "Reconnect should read fresh parameters")) return
                dialog.open()
                break
            case 8:
                var a = dialog.secondaryButton, b = dialog.primaryButton
                if (!window.check(a.visible && b.visible && a.width > 100 && Math.abs(a.width-b.width) <= 1 &&
                                  Math.abs(a.y-b.y) <= 1 && Math.abs(a.height-b.height) <= 1,
                                  "Dialog actions must have equal geometry")) return
                if (!window.check(String(dialog.background.color) === "#2c2928" &&
                                  String(dialog.contentItem.color) === "#f1eeeb", "Classic theme failed")) return
                App.Theme.navy = true
                if (!window.check(String(dialog.background.color) === "#182331" &&
                                  String(dialog.contentItem.color) === "#edf4fc", "Dialog contrast regression")) return
                dialog.close()
                finder.open()
                break
            case 9:
                finder.searchText = "  no such page "
                finder.choose(0)
                if (!window.check(finder.visible && !window.destination, "Empty result must not navigate")) return
                finder.searchText = "  WaRNings "
                finder.choose(0)
                if (!window.check(window.destination === "DATA/Messages", "Messages alias failed")) return
                break
            case 10:
                finder.open()
                break
            case 11:
                if (!window.check(!finder.searchText && finder.matches.length === 8, "Search must reset")) return
                finder.searchText = "mavftp"
                finder.choose(0)
                if (!window.check(window.destination === "MAVFTP/", "File manager shortcut failed")) return
                Qt.exit(0)
                break
            }
        }
    }
}
