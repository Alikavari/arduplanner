import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root
    visible: !startupSplashActive
    width: 1440; height: 850
    minimumWidth: 1024; minimumHeight: 650
    title: "ArduPlanner | Qt 0.1.0"
    color: Theme.window
    // Explicit QML palette: Basic style defaults may differ from QGuiApplication.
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
    font.family: "Sans Serif"; font.pixelSize: 13
    readonly property var d: vehicle.data
    readonly property color accent: Theme.accent
    readonly property color foreground: Theme.foreground
    readonly property color muted: Theme.muted
    readonly property color panel: Theme.panel
    readonly property color line: Theme.border
    property string page: "DATA"
    property bool hudFocused: false
    readonly property bool anyModalOpen: finder.visible || connectDialog.visible || ftpPage.modalOpen || quitDialog.visible || gestureGuide.visible || configPage.modalOpen || setupPage.modalOpen || planPage.modalOpen
    QtObject {
        id: sharedMapPreferences
        property string provider: String(uiSettings.read("mapProvider", "street")) === "satellite" ? "satellite" : "street"
        property bool online: mapInitiallyOnline && Boolean(uiSettings.read("mapOnline", true))
        onProviderChanged: { uiSettings.write("mapProvider",provider) }
        onOnlineChanged: { if(mapInitiallyOnline) uiSettings.write("mapOnline",online) }
    }
    property string gestureNotice: ""
    onPageChanged: {
        hudFocused = false
        if (vehicle.setup.busy && page !== "SETUP") page = "SETUP"
    }
    function toggleHudFocus() {
        if (page === "DATA") hudFocused = !hudFocused
    }
    function copyQuickValue(label, reading) {
        if (reading === "—" || reading.indexOf("—") >= 0) {
            gestureNotice = "No complete value available to copy"
        } else {
            gestureNotice = desktopActions.copyText(label + ": " + reading)
                ? "Copied " + label : "Clipboard unavailable"
        }
        gestureNoticeTimer.restart()
    }
    Timer {
        id: gestureNoticeTimer
        interval: 2200
        onTriggered: root.gestureNotice = ""
    }
    property string ftpReturnPage: "DATA"
    property string selectedSerialPort: String(uiSettings.read("toolbarPort", ""))
    property bool quitConfirmed: false
    property bool exitAfterTransferCancel: false
    property bool settingsReady: false
    function saveLayout() {
        if (!settingsReady) return
        uiSettings.saveSplitState("flightSplit", flightSplit.saveState())
        uiSettings.saveSplitState("hudSplit", leftSplit.saveState())
        uiSettings.write("layoutSaved", true)
        uiSettings.sync()
    }
    function resetLayout() {
        leftSplit.SplitView.preferredWidth = Math.round(flightSplit.width * 0.27)
        hudPanel.SplitView.preferredHeight = Math.round(leftSplit.height * 0.53)
        Qt.callLater(saveLayout)
    }
    onClosing: function(event) {
        if (vehicle.setup.busy) { event.accepted=false; page="SETUP"; return }
        if (vehicle.mission.busy) { event.accepted=false; page="PLAN"; return }
        if (vehicle.ftp.busy && !quitConfirmed) {
            event.accepted = false
            exitAfterTransferCancel = true
            quitDialog.open()
        } else {
            saveLayout()
        }
    }
    readonly property bool connectionError: !vehicle.active && !vehicle.autoDiscovery && vehicle.status !== "Disconnected" && vehicle.status.length > 0
    readonly property bool waitingForHeartbeat: vehicle.active && !vehicle.connected
    function openFtp() {
        if (vehicle.setup.busy) return
        if (page !== "MAVFTP") ftpReturnPage = page
        page = "MAVFTP"
    }
    function returnFromFtp() { page = ftpReturnPage }
    function updatePortChoices() {
        var choices = ["More options…"]
        for (var i = 0; i < vehicle.ports.length; ++i) choices.push(vehicle.ports[i])
        portBox.model = choices
        var index = choices.indexOf(selectedSerialPort)
        portBox.currentIndex = index > 0 ? index : 0
    }
    property string dataTab: "Quick"
    readonly property var dataTabs: ["Quick", "Messages", "Gauges", "Status"]
    function stepDataTab(delta) {
        var i = Math.max(0, Math.min(dataTabs.length-1, dataTabs.indexOf(dataTab)+delta))
        dataTab = dataTabs[i]
    }
    readonly property var nav: ["DATA","PLAN","SETUP","CONFIG","MAVFTP"]
    function val(key, digits, unit) { return d[key] === undefined || !isFinite(Number(d[key])) ? "—" : Number(d[key]).toFixed(digits) + unit }
    function gps() { return d.fix === undefined ? "—" : d.fix === 8 ? "PPP" : d.fix === 7 ? "Static fix" : d.fix === 6 ? "RTK fix" : d.fix === 5 ? "RTK float" : d.fix === 4 ? "DGPS" : d.fix === 3 ? "3D fix" : d.fix === 2 ? "2D fix" : "No fix" }
    function metric(spec) {
        var k=spec[1];
        if(k==="gps") return gps()+" / "+val("sats",0," sats");
        if(k==="mode" || k==="ekf") return d[k]===undefined ? "—" : String(d[k]);
        if(k==="armed") return d.armed===undefined ? "—" : d.armed ? "Yes" : "No";
        if(k==="range" && d.rangeDown!==undefined) k="rangeDown";
        return val(k,spec[2],spec[3]);
    }
    function connectSelected() {
        if (vehicle.setup.busy) return
        if (vehicle.active) {
            if (vehicle.ftp.busy) {
                exitAfterTransferCancel = false
                quitDialog.open()
            } else vehicle.disconnectVehicle()
            return
        }
        if (portBox.currentIndex > 0) vehicle.openSerial(portBox.currentText, Number(baudBox.currentText))
        else {
            vehicle.setAutoDiscovery(false, 14550, true)
            connectDialog.open()
        }
    }
    Component.onCompleted: {
        Theme.navy = uiSettings.read("theme", "classic") === "navy"
        vehicle.refreshPorts()
        updatePortChoices()
        var savedBaud = baudBox.find(String(uiSettings.read("toolbarBaud", "115200")))
        if (savedBaud >= 0) baudBox.currentIndex = savedBaud
        Qt.callLater(function() {
            var h = uiSettings.splitState("flightSplit")
            var v = uiSettings.splitState("hudSplit")
            if (uiSettings.read("layoutSaved", false)) {
                flightSplit.restoreState(h)
                leftSplit.restoreState(v)
            }
            root.settingsReady = true
        })
    }
    Connections {
        target: vehicle
        function onPortsChanged() { root.updatePortChoices() }
    }
    ParameterAutoRead {
        backend: vehicle
        demandKey: root.page === "CONFIG" ? "CONFIG" :
                   root.page === "SETUP" && setupPage.selected !== "USB Joystick" ? "SETUP/" + setupPage.selected : ""
    }
    ConnectDialog { id: connectDialog }
    PageFinder {
        id: finder
        onSelected: function(destination, tab) {
            if (vehicle.setup.busy) return
            if (destination === "MAVFTP") {
                root.openFtp()
                return
            }
            root.page = destination
            if (tab) {
                root.hudFocused = false
                root.dataTab = tab
            }
        }
    }
    Shortcut {
        sequence: "Ctrl+K"
        enabled: !root.anyModalOpen && !vehicle.setup.busy
        onActivated: finder.open()
    }
    Shortcut { sequence: "F1"; enabled: !root.anyModalOpen; onActivated: gestureGuide.open() }
    AppDialog {
        id: gestureGuide
        title: "Shortcuts and gestures"
        modal: true
        anchors.centerIn: parent
        width: Math.min(root.width - 40, 440)
        secondaryText: "Close"
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: "Ctrl+K   Find a page or tool\nAlt+1–4   Flight, Plan, Setup, Parameters\nCtrl+Shift+F   File manager\nCtrl+J   Toggle terminal in Files\nTab   Complete a terminal command or name\nF1   This guide\n\nDouble-click HUD: enlarge or restore the flight display. Esc also restores it.\n\nDouble-click map: zoom in at the pointer; Shift + double-click: zoom out. These gestures pause GPS following.\n\nMiddle-click Quick Data: copy the displayed label and value.\n\nScroll over DATA tabs: move between tabs.\n\nAll gestures are local UI actions; none sends flight commands."
        }
    }
    Shortcut {
        sequence: "Esc"
        enabled: root.hudFocused && !root.anyModalOpen
        onActivated: root.hudFocused = false
    }
    AppDialog {
        id: quitDialog
        title: "File operation in progress"
        modal: true
        anchors.centerIn: parent
        width: Math.min(root.width - 40, 440)
        primaryText: root.exitAfterTransferCancel ? "Cancel operation and exit" : "Cancel operation and disconnect"
        secondaryText: "Keep working"
        onOpened: secondaryButton.forceActiveFocus()
        onAccepted: {
            vehicle.ftp.cancel()
            if (root.exitAfterTransferCancel) {
                root.quitConfirmed = true
                root.close()
            } else vehicle.disconnectVehicle()
        }
        Label {
            width: parent.width
            text: "A MAVFTP operation is still running. " + (root.exitAfterTransferCancel ? "Exiting" : "Disconnecting") + " cancels the transfer; an interrupted upload may leave a temporary remote file."
            wrapMode: Text.WordWrap
        }
    }
    Shortcut { sequence: "Alt+1"; enabled: !root.anyModalOpen; onActivated: root.page = "DATA" }
    Shortcut { sequence: "Alt+2"; enabled: !root.anyModalOpen; onActivated: root.page = "PLAN" }
    Shortcut { sequence: "Alt+3"; enabled: !root.anyModalOpen; onActivated: root.page = "SETUP" }
    Shortcut { sequence: "Alt+4"; enabled: !root.anyModalOpen; onActivated: root.page = "CONFIG" }
    Shortcut { sequence: "Ctrl+Shift+F"; enabled: !root.anyModalOpen; onActivated: root.openFtp() }
    Shortcut {
        sequence: "Ctrl+J"
        enabled: root.page === "MAVFTP" && !root.anyModalOpen
        onActivated: ftpPage.toggleTerminal()
    }
    component SmallButton: Button {
        id: b
        font.pixelSize: 12; font.bold: true
        padding: 8
        implicitHeight: 32
        background: Rectangle { radius: 6; color: b.down ? Theme.pressed : b.hovered ? Theme.hover : Theme.button; border.color: b.activeFocus ? root.accent : root.line }
        contentItem: Text { text: b.text; color: b.enabled ? root.foreground : root.muted; font: b.font; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
    }
    component ToolIcon: Canvas {
        id: ico
        property int kind: 0
        property color ink: "#80bedb"
        onInkChanged: requestPaint()
        onKindChanged: requestPaint()
        onPaint: {
            var c=getContext("2d"); c.clearRect(0,0,width,height); c.save(); c.scale(width/32,height/32);
            c.strokeStyle=ink; c.fillStyle=ink; c.lineWidth=1.6; c.lineCap="round"; c.lineJoin="round";
            function path(p) { c.beginPath(); c.moveTo(p[0],p[1]); for(var i=2;i<p.length;i+=2)c.lineTo(p[i],p[i+1]); c.stroke(); }
            function dot(x,y,r) { c.beginPath();c.arc(x,y,r,0,Math.PI*2);c.stroke(); }
            if(kind===0){dot(16,16,12);path([4,16,9,16,12,10,16,22,20,13,23,16,28,16]);}
            if(kind===1){path([6,24,12,7,21,19,27,6]);dot(6,24,2.4);dot(12,7,2.4);dot(21,19,2.4);dot(27,6,2.4);}
            if(kind===2){for(var j=0;j<3;j++){var x=7+j*9,y=[11,21,15][j];path([x,4,x,y-3]);path([x,y+3,x,28]);c.strokeRect(x-3,y-3,6,6);}}
            if(kind===3){dot(16,16,10);dot(16,16,4);for(var k=0;k<8;k++){var a=k*Math.PI/4;path([16+10*Math.cos(a),16+10*Math.sin(a),16+14*Math.cos(a),16+14*Math.sin(a)]);}}
            if(kind===4){path([3,25,3,7,13,7,16,11,29,11,29,25,3,25]);path([4,15,28,15]);}
            c.restore();
        }
    }
    header: ColumnLayout {
        spacing: 1
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 48; color: Theme.header
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 14; spacing: 12
                Text { text: "<font color='" + Theme.foreground + "'>Ardu</font><font color='" + Theme.accent + "'>Planner</font>"; textFormat: Text.RichText; font.pixelSize: 22; font.bold: true }
                Text { visible: root.width > 1210; text: "v0.1.0"; color: root.muted; font.pixelSize: 11; font.bold: true }
                SmallButton {
                    text: "Find page    Ctrl+K"
                    enabled: !vehicle.setup.busy && !root.anyModalOpen
                    onClicked: finder.open()
                }
                Item { Layout.fillWidth: true }
                SmallButton {
                    visible: vehicle.ftp.busy && root.page !== "MAVFTP"
                    text: vehicle.ftp.transfer.length ? "MAVFTP " + Math.round(vehicle.ftp.progress * 100) + "%" : "MAVFTP • Busy"
                    onClicked: root.openFtp()
                    ToolTip.visible: hovered
                    ToolTip.text: vehicle.ftp.status + " (Ctrl+Shift+F)"
                }
                SmallButton {
                    visible: root.page === "DATA" && (root.width > 1150 || !vehicle.ftp.busy)
                    text: "Reset layout"
                    enabled: !root.hudFocused
                    onClicked: root.resetLayout()
                    ToolTip.visible: hovered
                    ToolTip.text: "Restore the default HUD and map panel sizes"
                }
                ComboBox {
                    id: themeBox
                    objectName: "themeSelector"
                    Accessible.name: "Color theme"
                    Layout.preferredWidth: 116
                    Layout.preferredHeight: 32
                    model: ["Classic", "Navy"]
                    currentIndex: Theme.navy ? 1 : 0
                    onActivated: function(index) {
                        Theme.navy = index === 1
                        uiSettings.write("theme", Theme.navy ? "navy" : "classic")
                        uiSettings.sync()
                    }
                    ToolTip.visible: hovered
                    ToolTip.text: "Color theme"
                    indicator: Rectangle {
                        x: parent.width - 23; y: (parent.height - height) / 2
                        width: 11; height: 11; radius: 6; color: Theme.accent
                    }
                }
                SmallButton {
                    text: "Help   F1"
                    onClicked: gestureGuide.open()
                    ToolTip.visible: hovered
                    ToolTip.text: "Show mouse gestures and navigation shortcuts"
                }
                Text { visible: root.width > 1180 || !vehicle.ftp.busy; text: "LINK " + root.val("link",0,"%"); color: vehicle.connected ? root.accent : root.muted; font.bold: true }
                Text {
                    text: vehicle.connected ? "●  CONNECTED" : vehicle.active ? "●  WAITING" : vehicle.autoDiscovery ? "●  AUTO SCAN" : "●  DISCONNECTED"
                    color: vehicle.connected ? "#64dfb4" : vehicle.active || vehicle.autoDiscovery ? "#e9b569" : "#e58888"
                    font.bold: true
                    ToolTip.visible: linkHover.hovered
                    ToolTip.text: vehicle.linkDescription.length ? vehicle.linkDescription : vehicle.status
                    HoverHandler { id: linkHover }
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 60; color: root.panel
            RowLayout {
                anchors.fill: parent; anchors.margins: 6; spacing: 4
                Repeater {
                    model: root.nav
                    delegate: Button {
                        id: navButton
                        required property int index
                        required property string modelData
                        readonly property bool selected: root.page === modelData
                        text: ["Flight", "Plan", "Setup", "Parameters", "Files"][index]
                        Layout.preferredWidth: (index === 3 ? 122 : 88) - (root.width < 1150 ? 9 : 0)
                        Layout.fillHeight: true
                        enabled: !vehicle.setup.busy || selected
                        padding: 0
                        onClicked: {
                            if (modelData === "MAVFTP") root.openFtp()
                            else root.page = modelData
                        }
                        ToolTip.visible: hovered
                        ToolTip.delay: 500
                        ToolTip.text: modelData + (index < 4 ? " (Alt+" + (index+1) + ")" : " (Ctrl+Shift+F)")
                        background: Rectangle {
                            radius: 8
                            color: navButton.selected ? Theme.selection : navButton.hovered ? Theme.button : "transparent"
                            border.color: navButton.visualFocus ? root.accent : "transparent"
                        }
                        contentItem: Item {
                            Row {
                                anchors.centerIn: parent
                                spacing: 5
                                ToolIcon {
                                    width: 20; height: 20
                                    kind: navButton.index
                                    ink: navButton.selected ? root.accent : root.muted
                                }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: navButton.text
                                    color: navButton.selected ? root.accent : root.foreground
                                    font.pixelSize: 12; font.bold: true
                                }
                            }
                        }
                    }
                }
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumWidth: 0
                    Image {
                        objectName: "arduPilotLogo"
                        anchors.right: parent.right
                        anchors.rightMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.max(0, Math.min(210, parent.width - 8))
                        height: 32
                        source: "assets/ardu_logo_dark.png"
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        mipmap: true
                        Accessible.role: Accessible.Graphic
                        Accessible.name: "ArduPilot"
                    }
                }

                ColumnLayout {
                    spacing: 3
                    ComboBox {
                        id: portBox
                        Layout.preferredWidth: 145
                        Layout.preferredHeight: 30
                        enabled: !vehicle.active
                        model: ["More options…"]
                        currentIndex: 0
                        onActivated: {
                            root.selectedSerialPort = currentIndex > 0 ? currentText : ""
                            uiSettings.write("toolbarPort", root.selectedSerialPort)
                        }
                        ToolTip.visible: hovered
                        ToolTip.text: currentIndex > 0 ? currentText : "Choose serial, UDP or TCP in Connect"
                    }
                    Text { text: "Connection"; color: root.muted; font.pixelSize: 11 }
                }
                ColumnLayout {
                    spacing: 3
                    ComboBox { id: baudBox; Layout.preferredWidth: 93; Layout.preferredHeight: 30; enabled: !vehicle.active; model: ["115200","57600","921600","230400","460800","38400","9600"]; onActivated: uiSettings.write("toolbarBaud", currentText) }
                    Text { text: "Baud rate"; color: root.muted; font.pixelSize: 11 }
                }
                SmallButton {
                    text: vehicle.autoDiscovery ? "Auto: On" : "Auto: Off"
                    enabled: !vehicle.active
                    onClicked: {
                        var enabledNow = !vehicle.autoDiscovery
                        vehicle.setAutoDiscovery(enabledNow, 14550, true)
                        uiSettings.write("autoConnect", enabledNow)
                        uiSettings.sync()
                    }
                    ToolTip.visible: hovered
                    ToolTip.text: vehicle.active ? "Disconnect first to change auto discovery" : "Automatically detect recognized USB autopilots/radios and listen on UDP 14550. Manual disconnect pauses discovery until you enable it again."
                }
                SmallButton {
                    text: "Scan"; enabled: !vehicle.active
                    onClicked: vehicle.refreshPorts()
                    ToolTip.visible: hovered
                    ToolTip.text: vehicle.ports.length + " serial port(s) detected. Refresh USB / serial devices."
                }
                SmallButton {
                    id: connectionButton
                    text: vehicle.connected ? "Disconnect" : vehicle.active ? "Cancel" : "Connect"; Layout.preferredWidth: 100
                    enabled: !vehicle.setup.busy
                    onClicked: root.connectSelected()
                    background: Rectangle { radius: 7; color: !connectionButton.enabled ? root.muted : connectionButton.down ? Theme.active : connectionButton.hovered ? Theme.buttonHover : root.accent }
                    contentItem: Text { text: connectionButton.text; color: Theme.ink; font: connectionButton.font; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            visible: root.waitingForHeartbeat || root.connectionError
            color: root.connectionError ? "#492d2b" : "#3b3426"
            border.color: root.connectionError ? "#a85e56" : "#8a7147"
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 8
                spacing: 8
                Text {
                    text: root.connectionError ? "Connection failed" : "Waiting for vehicle"
                    font.bold: true
                    color: root.connectionError ? "#ffb4ad" : "#f2ca84"
                }
                Text {
                    Layout.fillWidth: true
                    text: vehicle.status
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    color: root.foreground
                    ToolTip.visible: connectionDetailHover.hovered
                    ToolTip.text: text
                    HoverHandler { id: connectionDetailHover }
                }
                SmallButton {
                    text: root.connectionError ? "Connection options" : "Cancel"
                    onClicked: {
                        if (vehicle.active) root.connectSelected()
                        else connectDialog.open()
                    }
                }
                SmallButton {
                    visible: root.connectionError
                    text: "Dismiss"
                    onClicked: vehicle.disconnectVehicle()
                }
            }
        }
    }
    Item {
        anchors.fill: parent; anchors.margins: 7
        SplitView {
            id: flightSplit
            anchors.fill: parent; visible: root.page==="DATA" && !root.hudFocused; orientation: Qt.Horizontal
            onResizingChanged: if (!resizing && root.settingsReady && !root.hudFocused) root.saveLayout()
            handle: Rectangle { implicitWidth: 7; color: SplitHandle.pressed ? root.accent : SplitHandle.hovered ? "#71605a" : Theme.base }
            SplitView {
                id: leftSplit
                orientation: Qt.Vertical
                SplitView.preferredWidth: Math.round(flightSplit.width*0.27)
                SplitView.minimumWidth: 300; SplitView.maximumWidth: 650
                onResizingChanged: if (!resizing && root.settingsReady && !root.hudFocused) root.saveLayout()
                handle: Rectangle { implicitHeight: 7; color: SplitHandle.pressed ? root.accent : SplitHandle.hovered ? "#71605a" : Theme.base }
                FlightDisplay {
                    id: hudPanel
                    SplitView.preferredHeight: Math.round(leftSplit.height*0.53)
                    SplitView.minimumHeight: 230
                    MouseArea {
                        anchors.fill: parent
                        z: 5
                        acceptedButtons: Qt.LeftButton
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onDoubleClicked: root.toggleHudFocus()
                        ToolTip.visible: containsMouse && !pressed
                        ToolTip.delay: 900
                        ToolTip.text: "Double-click to enlarge the HUD"
                    }
                }
                Rectangle {
                    SplitView.fillHeight: true; SplitView.minimumHeight: 165; color: root.panel; border.color: root.line; clip: true
                    ColumnLayout {
                        anchors.fill: parent; anchors.margins: 5; spacing: 4
                        RowLayout {
                            id: tabBar
                            Layout.fillWidth: true
                            Layout.fillHeight: false
                            Layout.minimumHeight: 34
                            Layout.preferredHeight: 34
                            Layout.maximumHeight: 34
                            spacing: 2
                            property real wheelRemainder: 0
                            WheelHandler {
                                target: null
                                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                                onWheel: function(event) {
                                    var dy = event.angleDelta.y !== 0 ? event.angleDelta.y : event.angleDelta.x
                                    if (dy === 0) return
                                    if (tabBar.wheelRemainder * dy < 0) tabBar.wheelRemainder = 0
                                    tabBar.wheelRemainder += dy
                                    while (Math.abs(tabBar.wheelRemainder) >= 120) {
                                        var direction = tabBar.wheelRemainder > 0 ? -1 : 1
                                        root.stepDataTab(direction)
                                        tabBar.wheelRemainder += direction * 120
                                    }
                                    event.accepted = true
                                }
                            }
                            Repeater {
                                model: root.dataTabs
                                delegate: SmallButton {
                                    id: tabBtn
                                    required property string modelData
                                    readonly property bool selected: root.dataTab === modelData
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: implicitWidth
                                    padding: 6
                                    text: modelData
                                    onClicked: root.dataTab = modelData
                                    background: Rectangle {
                                        radius: 6
                                        color: tabBtn.selected ? root.accent : tabBtn.hovered ? Theme.light : Theme.button
                                        border.color: tabBtn.visualFocus ? root.foreground : "transparent"
                                    }
                                    contentItem: Text {
                                        text: tabBtn.text
                                        font: tabBtn.font
                                        color: tabBtn.selected ? Theme.ink : root.foreground
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                            }
                        }
                        ScrollView {
                            id: quickScroll; Layout.fillWidth: true; Layout.fillHeight: true; visible: root.dataTab==="Quick"; clip: true
                            contentWidth: availableWidth; ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                            GridLayout {
                                width: quickScroll.availableWidth; columns: 2; columnSpacing: 6; rowSpacing: 6
                                Repeater {
                                    model: [
                                        ["Altitude (relative)","alt",1," m"], ["Ground speed","speed",1," m/s"],
                                        ["Roll","roll",1,"°"], ["Vertical speed","climb",1," m/s"],
                                        ["Battery","voltage",2," V"], ["GPS","gps",0,""],
                                        ["Heading","heading",0,"°"], ["Mode","mode",0,""],
                                        ["Rangefinder","range",2," m"], ["Battery remaining","battery",0,"%"]
                                    ]
                                    delegate: Rectangle {
                                        id: cell
                                        required property var modelData
                                        readonly property string reading: root.metric(modelData)
                                        Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.minimumHeight: 45; Layout.preferredHeight: 48; Layout.maximumHeight: 48
                                        radius: 7
                                        color: quickHover.hovered ? Theme.button : Theme.mapBackground
                                        border.color: quickHover.hovered ? root.accent : root.line
                                        HoverHandler { id: quickHover }
                                        ToolTip.visible: quickHover.hovered
                                        ToolTip.delay: 450
                                        ToolTip.text: cell.modelData[0] + ": " + cell.reading + "\nMiddle-click to copy"
                                        TapHandler {
                                            acceptedButtons: Qt.MiddleButton
                                            onTapped: root.copyQuickValue(cell.modelData[0], cell.reading)
                                        }
                                        Column {
                                            anchors.fill: parent; anchors.margins: 6; spacing: 2
                                            Text { width: parent.width; text: modelData[0]; color: root.muted; font.pixelSize: 11; elide: Text.ElideRight }
                                            Text { width: parent.width; text: cell.reading; color: cell.reading==="—" ? root.muted : root.foreground; font.pixelSize: 15; font.bold: true; elide: Text.ElideRight }
                                        }
                                    }
                                }
                            }
                        }
                        StatusPage {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: root.dataTab === "Status"
                            telemetry: root.d
                            rawTelemetry: vehicle.statusRaw
                            rawKeys: vehicle.statusRawKeys
                            onCopyRequested: function(key, value) { root.copyQuickValue(key, value) }
                            linkConnected: vehicle.connected
                        }
                        MessagesPage {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: root.dataTab === "Messages"
                            backend: vehicle
                        }
                        GaugesPage {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            visible: root.dataTab === "Gauges"
                            telemetry: root.d
                        }
                    }
                }
            }
            OfflineMap { mapPreferences: sharedMapPreferences; SplitView.fillWidth: true; SplitView.minimumWidth: 420; onFtpRequested: root.openFtp() }
        }
        // The regular SplitView is retained; focus mode never rewrites its sizes.
        Rectangle {
            anchors.fill: parent
            visible: root.page === "DATA" && root.hudFocused
            color: root.panel
            border.color: root.line
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 6
                spacing: 5
                RowLayout {
                    Layout.fillWidth: true
                    Text { text: "HUD FOCUS  •  Map hidden"; color: root.foreground; font.bold: true }
                    Item { Layout.fillWidth: true }
                    SmallButton { text: "Restore layout (Esc)"; onClicked: root.hudFocused = false }
                }
                Loader {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    active: root.page === "DATA" && root.hudFocused
                    sourceComponent: FlightDisplay {
                        MouseArea {
                            anchors.fill: parent
                            z: 5
                            acceptedButtons: Qt.LeftButton
                            cursorShape: Qt.PointingHandCursor
                            onDoubleClicked: root.toggleHudFocus()
                        }
                    }
                }
            }
        }
        PlanPage {
            id: planPage
            anchors.fill: parent
            visible: root.page === "PLAN"
            mapPreferences: sharedMapPreferences
        }
        SetupPage {
            id: setupPage
            anchors.fill: parent
            visible: root.page === "SETUP"
            backend: vehicle
        }
        ConfigPage {
            id: configPage
            anchors.fill: parent
            visible: root.page === "CONFIG"
            activePage: visible
            backend: vehicle
            onFtpRequested: root.openFtp()
        }
        MavFtpPage {
            id: ftpPage
            anchors.fill: parent
            visible: root.page === "MAVFTP"
            activePage: visible
            backPage: root.ftpReturnPage
            ftp: vehicle.ftp
            onBackRequested: root.returnFromFtp()
        }
    }
    footer: Rectangle {
        height: 29; color: Theme.header
        RowLayout {
            anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
            Text {
                text: vehicle.linkDescription.length ? vehicle.linkDescription + " • " + vehicle.status : vehicle.status
                textFormat: Text.PlainText
                elide: Text.ElideRight
                Layout.fillWidth: true
                color: root.connectionError ? "#ffb4ad" : root.muted
                font.pixelSize: 11
                ToolTip.visible: footerHover.hovered
                ToolTip.text: text
                HoverHandler { id: footerHover }
            }
            Text {
                visible: root.gestureNotice.length > 0
                text: root.gestureNotice
                color: root.accent
                font.pixelSize: 11
                font.bold: true
            }
            Text { text: "NO ARM / MODE COMMANDS"; color: root.accent; font.pixelSize: 10; font.bold: true }
        }
    }
}
