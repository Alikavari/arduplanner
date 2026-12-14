import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: page
    required property var backend
    readonly property var labels: ["EMERGENCY", "ALERT", "CRITICAL", "ERROR", "WARNING", "NOTICE", "INFO", "DEBUG"]
    function severityName(n) { return n >= 0 && n < labels.length ? labels[n] : "UNKNOWN" }
    function severityColor(n) { return n <= 3 ? "#ef8b8b" : n === 4 ? "#efbf75" : n === 5 ? "#94c9eb" : "#d8d5d1" }
    readonly property var filtered: {
        var out = []
        var all = backend.statusMessages
        var needle = searchBox.text.toLowerCase()
        for (var i = 0; i < all.length; ++i) {
            var m = all[i]
            if (filterBox.currentIndex === 1 && m.severity > 4) continue
            if (filterBox.currentIndex === 2 && m.severity > 3) continue
            if (needle.length && (m.text + " " + severityName(m.severity)).toLowerCase().indexOf(needle) < 0) continue
            out.push(m)
        }
        return out
    }
    function followLatest() { if (visible && followBox.checked && logList.count) logList.positionViewAtEnd() }
    ListModel { id: messageModel }
    function sameMessage(old, next) {
        return old.timeText === String(next.time) && old.severityCode === Number(next.severity) && old.messageText === String(next.text)
    }
    function syncMessages() {
        var incoming = filtered
        if (!incoming.length) { messageModel.clear(); return }
        // Retain the overlapping suffix when new messages arrive or the 500-entry history rolls over.
        var start = -1
        for (var i = 0; i < messageModel.count; ++i) {
            if (!sameMessage(messageModel.get(i), incoming[0])) continue
            var overlap = messageModel.count - i
            if (overlap > incoming.length) continue
            var equal = true
            for (var j = 0; j < overlap; ++j) {
                if (!sameMessage(messageModel.get(i+j), incoming[j])) { equal = false; break }
            }
            if (equal) { start = i; break }
        }
        if (start < 0) messageModel.clear()
        else if (start > 0) messageModel.remove(0, start)
        for (var k = messageModel.count; k < incoming.length; ++k) {
            var row = incoming[k]
            messageModel.append({timeText: String(row.time), severityCode: Number(row.severity), messageText: String(row.text)})
        }
        Qt.callLater(followLatest)
    }
    Component.onCompleted: Qt.callLater(syncMessages)
    onFilteredChanged: Qt.callLater(syncMessages)
    function pauseFollowing() { if (followBox.checked) followBox.checked = false }
    onVisibleChanged: Qt.callLater(followLatest)
    ColumnLayout {
        anchors.fill: parent
        spacing: 4
        RowLayout {
            Layout.fillWidth: true
            Layout.minimumHeight: 30
            Layout.maximumHeight: 30
            ComboBox {
                id: filterBox
                model: ["All", "Warnings+", "Errors+"]
                Layout.preferredWidth: 103
                font.pixelSize: 11
            }
            TextField {
                id: searchBox
                Layout.fillWidth: true
                Layout.minimumWidth: 35
                placeholderText: "Search"
                color: Theme.foreground
                font.pixelSize: 11
                background: Rectangle { color: Theme.base; border.color: Theme.pressed; radius: 2 }
            }
            Button {
                text: "Clear"
                Layout.preferredWidth: 52
                onClicked: page.backend.clearStatusMessages()
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: Theme.base
            border.color: Theme.border
            clip: true
            ListView {
                id: logList
                anchors.fill: parent
                anchors.margins: 3
                clip: true
                spacing: 2
                model: messageModel
                onMovementStarted: page.pauseFollowing()
                WheelHandler {
                    target: null
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onWheel: function(event) {
                        if (event.angleDelta.y > 0 || event.pixelDelta.y > 0) page.pauseFollowing()
                        event.accepted = false
                    }
                }
                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                    onPressedChanged: if (pressed) page.pauseFollowing()
                }
                delegate: Rectangle {
                    id: entry
                    required property string timeText
                    required property int severityCode
                    required property string messageText
                    required property int index
                    width: Math.max(0, logList.width-12)
                    height: content.implicitHeight+8
                    color: index % 2 ? Theme.row : Theme.panel
                    Rectangle { width: 3; height: parent.height; color: page.severityColor(entry.severityCode) }
                    Column {
                        id: content
                        x: 8; y: 4; width: Math.max(0,parent.width-13)
                        spacing: 2
                        Text {
                            width: parent.width
                            text: entry.timeText + "  " + page.severityName(entry.severityCode)
                            color: page.severityColor(entry.severityCode)
                            font.pixelSize: 10; font.bold: true
                            elide: Text.ElideRight
                        }
                        TextEdit {
                            width: parent.width
                            text: entry.messageText
                            textFormat: TextEdit.PlainText
                            color: Theme.foreground
                            font.pixelSize: 12
                            readOnly: true
                            selectByMouse: true
                            wrapMode: TextEdit.Wrap
                        }
                    }
                }
            }
            Text {
                anchors.centerIn: parent
                width: parent.width-20
                visible: logList.count === 0
                text: page.backend.statusMessages.length ? "No matching messages" : page.backend.connected ? "Waiting for STATUSTEXT messages…" : "No vehicle messages"
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
                color: Theme.muted
                font.pixelSize: 12
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.maximumHeight: 26
            Text { text: page.filtered.length + " / " + page.backend.statusMessages.length; color: Theme.muted; font.pixelSize: 11 }
            Text { visible: !followBox.checked; text: "Paused"; color: "#efbf75"; font.pixelSize: 11 }
            Item { Layout.fillWidth: true }
            CheckBox {
                id: followBox
                text: "Follow latest"
                checked: true
                font.pixelSize: 11
                onCheckedChanged: if (checked) Qt.callLater(page.followLatest)
            }
        }
    }
}
