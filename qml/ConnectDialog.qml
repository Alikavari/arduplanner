import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
AppDialog {
    id: dialog
    title: "Connect to ArduPilot"
    modal: true
    anchors.centerIn: parent
    width: 420
    primaryText: "Connect"
    primaryEnabled: validEndpoint
    readonly property bool validEndpoint: transport.currentIndex === 0 ? port.editText.trim().length > 0 :
        transport.currentIndex === 1 ? udpPort.acceptableInput : host.text.trim().length > 0 && tcpPort.acceptableInput
    Component.onCompleted: {
        transport.currentIndex = Math.max(0, Math.min(2, Number(uiSettings.read("transport", 0))))
        port.editText = String(uiSettings.read("dialogPort", ""))
        var b = baud.find(String(uiSettings.read("dialogBaud", "115200")))
        if (b >= 0) baud.currentIndex = b
        udpPort.text = String(uiSettings.read("udpPort", "14550"))
        host.text = String(uiSettings.read("tcpHost", "127.0.0.1"))
        tcpPort.text = String(uiSettings.read("tcpPort", "5760"))
    }
    onOpened: {
        scanPorts()
    }
    function scanPorts() {
        var previous = port.editText
        vehicle.refreshPorts()
        if (previous.length) port.editText = previous
        else if (vehicle.ports.length) port.currentIndex = 0
    }
    onAccepted: {
        uiSettings.write("transport", transport.currentIndex)
        uiSettings.write("dialogPort", port.editText.trim())
        uiSettings.write("dialogBaud", baud.currentText)
        uiSettings.write("udpPort", udpPort.text)
        uiSettings.write("tcpHost", host.text.trim())
        uiSettings.write("tcpPort", tcpPort.text)
        uiSettings.sync()
        if (transport.currentIndex === 0) vehicle.openSerial(port.editText.trim(), Number(baud.currentText))
        else if (transport.currentIndex === 1) vehicle.openUdp(Number(udpPort.text))
        else vehicle.openTcp(host.text.trim(), Number(tcpPort.text))
    }
    contentItem: ColumnLayout {
        spacing: 10
        Label { text: "Transport" }
        ComboBox { id: transport; Layout.fillWidth: true; model: ["Serial / USB", "UDP listener", "TCP client"] }
        RowLayout {
            visible: transport.currentIndex === 0; Layout.fillWidth: true
            ComboBox { id: port; editable: true; model: vehicle.ports; Layout.fillWidth: true }
            Button { text: "Scan"; onClicked: dialog.scanPorts() }
        }
        Label {
            visible: transport.currentIndex === 0 && vehicle.ports.length === 0
            text: "No serial devices detected. Plug in the controller, scan again, or enter its device path."
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
            color: "#efbf75"
        }
        Label { visible: transport.currentIndex === 0; text: "Baud rate" }
        ComboBox { id: baud; visible: transport.currentIndex === 0; Layout.fillWidth: true; model: ["57600", "115200", "921600", "230400", "460800", "38400", "9600"] ; currentIndex: 1 }
        Label { visible: transport.currentIndex === 1; text: "Local UDP port" }
        AppTextField { id: udpPort; visible: transport.currentIndex === 1; Layout.fillWidth: true; text: "14550"; validator: IntValidator { bottom: 1; top: 65535 } }
        Label { visible: transport.currentIndex === 2; text: "TCP host / port" }
        RowLayout {
            visible: transport.currentIndex === 2; Layout.fillWidth: true
            AppTextField { id: host; text: "127.0.0.1"; Layout.fillWidth: true }
            AppTextField { id: tcpPort; text: "5760"; Layout.preferredWidth: 90; validator: IntValidator { bottom: 1; top: 65535 } }
        }
        Label {
            visible: !dialog.validEndpoint
            text: transport.currentIndex === 0 ? "Enter a serial device path." : transport.currentIndex === 1 ? "Enter a port from 1 to 65535." : "Enter a host and a port from 1 to 65535."
            color: "#efbf75"
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }
        Label { text: "Connection is confirmed only after an ArduPilot heartbeat.\nTelemetry only — no arm, mode or mission commands."; wrapMode: Text.WordWrap; Layout.fillWidth: true; color: Theme.muted }
    }
}
