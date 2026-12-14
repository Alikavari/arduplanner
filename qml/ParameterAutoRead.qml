import QtQuick

Item {
    id: reader
    required property var backend
    property string demandKey: ""
    property bool attempted: false
    readonly property bool connected: backend && backend.connected
    readonly property bool eligible: connected && demandKey !== "" && !attempted &&
                                     backend.canRefreshParameters && !backend.parameters.complete
    onDemandKeyChanged: attempted = connected && backend.parameters.busy
    Connections {
        target: reader.backend ? reader.backend.parameters : null
        ignoreUnknownSignals: true
        function onBusyChanged() { reader.observeRead() }
        function onChanged() { reader.observeRead() }
    }
    function observeRead() {
        if (connected && demandKey !== "" && backend.parameters.busy) attempted = true
    }
    onConnectedChanged: if (!connected) attempted = false
    // Wait for an idle link, retry on a new page visit/reconnection, but never
    // continually restart a failed or cancelled download on the same page.
    Timer {
        interval: 100
        running: reader.eligible
        repeat: false
        onTriggered: {
            if (!reader.eligible) return
            reader.attempted = true
            reader.backend.refreshParameters()
        }
    }
}
