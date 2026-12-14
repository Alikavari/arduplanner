import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
Rectangle {
    id: panel
    color: Theme.panel; border.color: Theme.border; radius: 2
    signal ftpRequested()
    signal mapClicked(real lat, real lon)
    signal markerClicked(int index)
    required property QtObject mapPreferences
    property bool planning: false
    property bool addMode: false
    property var missionRows: []
    property int selectedItem: -1
    property int currentItem: -1
    readonly property string provider: mapPreferences.provider
    readonly property int maxZoom: provider === "satellite" ? 21 : 19
    function tileUrl(z,x,y) { return provider === "satellite" ? "https://services.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/"+z+"/"+y+"/"+x : "https://tile.openstreetmap.org/"+z+"/"+x+"/"+y+".png" }
    function pointVisible(r) {
        return r && [0,3,5,6,10,11].indexOf(Number(r.frame)) >= 0 && [16,17,18,19,21,22,30,31,36,82,84,85,92,94,179,188,189,191,195,201].indexOf(Number(r.command)) >= 0
    }
    function routePoint(r) { return pointVisible(r) && [16,17,18,19,21,22,30,31,36,82,84,85,94].indexOf(Number(r.command))>=0 }
    function screenX(lon) { var dx=px(lon)-px(centerLon); dx=((dx+world/2)%world+world)%world-world/2; return viewport.width/2+dx }
    function screenY(lat) { return py(lat)-viewport.topPx }
    function centerOn(lat,lon) { following=false; firstFix=true; centerLat=lat; centerLon=lon; zoom=Math.min(maxZoom,Math.max(16,zoom)) }
    function fitMission() {
        var points=missionRows.filter(function(r){return panel.pointVisible(r) && (r===missionRows[0] || Number(r.x)!==0 || Number(r.y)!==0)}); if(!points.length)return
        following=false; firstFix=true
        var base=Number(points[0].y), minLon=base,maxLon=base,minLat=90,maxLat=-90
        for(var i=0;i<points.length;i++){var r=points[i], lon=base+((Number(r.y)-base+540)%360)-180; minLon=Math.min(minLon,lon);maxLon=Math.max(maxLon,lon);minLat=Math.min(minLat,r.x);maxLat=Math.max(maxLat,r.x)}
        centerLon=((minLon+maxLon)/2+540)%360-180; centerLat=(minLat+maxLat)/2; zoom=maxZoom
        while(zoom>2 && ((maxLon-minLon)/360*world>Math.max(50,viewport.width-100)||Math.abs(py(maxLat)-py(minLat))>Math.max(50,viewport.height-100)))zoom--
    }
    onMaxZoomChanged: { if (zoom>maxZoom) zoom=maxZoom }

    readonly property var d: vehicle.data
    readonly property bool hasPosition: vehicle.connected && d.lat !== undefined && d.lon !== undefined &&
        isFinite(Number(d.lat)) && isFinite(Number(d.lon)) && Math.abs(Number(d.lat)) <= 90 &&
        Math.abs(Number(d.lon)) <= 180 && d.fix !== undefined && d.fix >= 3
    property bool following: !planning
    property bool firstFix: false
    readonly property bool online: mapPreferences.online
    property int zoom: 4
    property real centerLat: 32
    property real centerLon: 48
    readonly property real world: 256 * Math.pow(2, zoom)
    function px(lon) { return (lon+180)/360*world }
    function py(lat) { var a=Math.max(-85.05112878,Math.min(85.05112878,lat))*Math.PI/180; return (1-Math.log(Math.tan(a)+1/Math.cos(a))/Math.PI)/2*world }
    function lonAt(x) { return ((x/world*360)%360+360)%360-180 }
    function latAt(y) { return Math.atan(Math.sinh(Math.PI*(1-2*Math.max(0,Math.min(world,y))/world)))*180/Math.PI }
    function recenter() { if(hasPosition){ centerLat=d.lat;centerLon=d.lon; } }
    function zoomAt(next, x, y) {
        next = Math.max(2, Math.min(maxZoom, next))
        if (next === zoom) return
        // A manual zoom must not be overwritten when GPS returns.
        firstFix = true
        if (following) { zoom = next; return }
        var lon = lonAt(px(centerLon) + x)
        var lat = latAt(py(centerLat) + y)
        zoom = next
        centerLon = lonAt(px(lon) - x)
        centerLat = latAt(py(lat) - y)
    }
    // Explicit zoom gesture changes only the local map camera. Do not pause
    // following on an ineffective gesture at the zoom limit.
    function gestureZoom(direction, x, y) {
        var next = Math.max(2, Math.min(maxZoom, zoom + direction))
        if (next === zoom) return
        following = false
        zoomAt(next, x, y)
    }
    function followPosition() {
        if (!following || !hasPosition) return
        if (!firstFix) { zoom = 16; firstFix = true }
        recenter()
    }
    onDChanged: followPosition()
    onHasPositionChanged: followPosition()
    ColumnLayout {
        anchors.fill: parent; anchors.margins: 7; spacing: 5
        RowLayout {
            Layout.fillWidth: true
            Text { visible: panel.width > 560; text: panel.planning ? "MISSION MAP" : "FLIGHT DATA"; color: "#e9edf2"; font.bold: true; font.pixelSize: 12 }
            Text { visible: panel.width>650; text: panel.hasPosition ? "GPS POSITION" : "NO GPS FIX"; color: panel.hasPosition ? "#65c798" : "#9ba6b3"; font.pixelSize: 11; font.bold: true }
            Button {
                text: panel.online ? "Map on" : "Map off"
                onClicked: {
                    mapPreferences.online = !panel.online
                }
                ToolTip.visible: hovered
                ToolTip.text: panel.online ? "Disable online map tiles" : "Enable map tiles"
            }
            ComboBox {
                model: ["Street (OSM)", "Satellite (Esri)"]
                currentIndex: panel.provider === "satellite" ? 1 : 0
                onActivated: mapPreferences.provider = index === 1 ? "satellite" : "street"
                Layout.preferredWidth: 145
            }
            Button {
                text: "Center GPS"
                enabled: panel.hasPosition
                onClicked: { if(panel.planning) panel.centerOn(panel.d.lat,panel.d.lon); else {panel.following = true; panel.followPosition()} }
                ToolTip.visible: hovered
                ToolTip.text: "Center on vehicle and resume following"
            }
            Item { Layout.fillWidth: true }
            Button { visible: !panel.planning && panel.width > 755; text: "SD Card / MAVFTP"; onClicked: panel.ftpRequested() }

        }
        Rectangle {
            id: viewport
            Layout.fillWidth: true; Layout.fillHeight: true; radius: 0; color: Theme.base; clip: true
            readonly property bool emptyMap: !panel.online && !panel.planning && !panel.hasPosition
            readonly property real leftPx: panel.px(panel.centerLon)-width/2
            readonly property real topPx: panel.py(panel.centerLat)-height/2
            readonly property int baseX: Math.floor(leftPx/256)
            readonly property int baseY: Math.floor(topPx/256)
            readonly property int cols: Math.ceil(width/256)+1
            readonly property int rows: Math.ceil(height/256)+1
            readonly property int tileCount: Math.pow(2,panel.zoom)
            Repeater {
                model: panel.online && panel.visible ? viewport.cols*viewport.rows : 0
                delegate: Rectangle {
                    required property int index
                    readonly property int tx: viewport.baseX+index%viewport.cols
                    readonly property int ty: viewport.baseY+Math.floor(index/viewport.cols)
                    readonly property int wrappedX: ((tx%viewport.tileCount)+viewport.tileCount)%viewport.tileCount
                    x: tx*256-viewport.leftPx; y: ty*256-viewport.topPx
                    width: 256; height: 256; color: "#1c252d"; border.color: "#27343d"
                    Image {
                        id: tile
                        anchors.fill: parent; asynchronous: true; cache: true
                        source: ty>=0 && ty<viewport.tileCount ? panel.tileUrl(panel.zoom,wrappedX,ty) : ""
                    }
                    Text { anchors.centerIn: parent; visible: tile.status===Image.Error; text: "Tile unavailable"; color: "#87929e"; font.pixelSize: 11 }
                }
            }
            MouseArea {
                anchors.fill: parent; cursorShape: pressed ? Qt.ClosedHandCursor : panel.addMode ? Qt.CrossCursor : Qt.OpenHandCursor
                property real lastX; property real lastY
                property bool draggingMap: false
                property real wheelRemainder: 0
                onPressed: function(m) { lastX=m.x; lastY=m.y; draggingMap=false }
                onPositionChanged: function(m) {
                    if (!pressed) return
                    if (!draggingMap && Math.hypot(m.x-lastX, m.y-lastY) < 5) return
                    draggingMap = true
                    panel.following = false
                    panel.firstFix = true
                    panel.centerLon = panel.lonAt(panel.px(panel.centerLon)-(m.x-lastX))
                    panel.centerLat = panel.latAt(panel.py(panel.centerLat)-(m.y-lastY))
                    lastX=m.x; lastY=m.y
                }
                onClicked: function(m) {
                    if(panel.planning && panel.addMode && !draggingMap) {
                        panel.following=false;panel.firstFix=true
                        panel.mapClicked(panel.latAt(viewport.topPx+m.y),panel.lonAt(viewport.leftPx+m.x))
                    }
                }
                onDoubleClicked: function(m) {
                    if (!draggingMap && !panel.addMode) panel.gestureZoom((m.modifiers & Qt.ShiftModifier) ? -1 : 1,
                                                      m.x-width/2, m.y-height/2)
                }
                onWheel: function(w) {
                    var dy = w.angleDelta.y
                    if (!dy) return
                    if (wheelRemainder * dy < 0) wheelRemainder = 0
                    wheelRemainder += dy
                    while (Math.abs(wheelRemainder) >= 120) {
                        var step = wheelRemainder > 0 ? 1 : -1
                        panel.zoomAt(panel.zoom + step, w.x-width/2, w.y-height/2)
                        wheelRemainder -= step * 120
                    }
                    w.accepted = true
                }
            }
            Canvas {
                id: routeCanvas
                anchors.fill: parent; visible: panel.planning
                readonly property bool navyTheme: Theme.navy
                onNavyThemeChanged: requestPaint()
                onPaint: {
                    var ctx=getContext("2d");ctx.clearRect(0,0,width,height)
                    var started=false;ctx.beginPath();ctx.lineWidth=3;ctx.strokeStyle="#ffb64d"
                    for(var i=0;i<panel.missionRows.length;i++){
                        var r=panel.missionRows[i];if(!panel.routePoint(r))continue
                        // 0/0 in a NAV item often means use current position; do not invent a map point.
                        if(i>0 && Number(r.x)===0 && Number(r.y)===0)continue
                        var x=panel.screenX(r.y),y=panel.screenY(r.x)
                        if(!started){ctx.moveTo(x,y);started=true}else ctx.lineTo(x,y)
                    }ctx.stroke()
                }
                onWidthChanged: requestPaint(); onHeightChanged: requestPaint()
                Connections { target: panel; function onMissionRowsChanged(){routeCanvas.requestPaint()} function onCenterLatChanged(){routeCanvas.requestPaint()} function onCenterLonChanged(){routeCanvas.requestPaint()} function onZoomChanged(){routeCanvas.requestPaint()} }
            }
            Repeater {
                model: panel.planning ? panel.missionRows : []
                delegate: Rectangle {
                    required property int index
                    required property var modelData
                    visible: panel.pointVisible(modelData) && (index===0 || Number(modelData.x)!==0 || Number(modelData.y)!==0)
                    x: panel.screenX(modelData.y)-width/2; y: panel.screenY(modelData.x)-height/2
                    width: 28; height: 28; radius: 14
                    color: index===panel.selectedItem ? "#ffb64d" : index===0 ? "#6bc9ae" : "#263746"
                    border.color: index===panel.currentItem ? "#76ff7a" : "#ffffff"; border.width: index===panel.currentItem?3:1
                    Text { anchors.centerIn: parent; text: parent.index===0?"H":parent.index; color: parent.index===0 || parent.index===panel.selectedItem?"#161616":"white"; font.bold: true }
                    MouseArea { anchors.fill: parent; enabled: !panel.addMode; cursorShape: Qt.PointingHandCursor; onClicked: panel.markerClicked(parent.index) }
                }
            }
            Item {
                visible: panel.hasPosition
                width: 32; height: 32
                x: {var delta=panel.px(panel.d.lon||0)-panel.px(panel.centerLon);delta=((delta+panel.world/2)%panel.world+panel.world)%panel.world-panel.world/2;return viewport.width/2+delta-width/2}
                y: panel.py(panel.d.lat||0)-viewport.topPx-height/2
                Rectangle { anchors.fill: parent; radius: 16; color: "#cc20252c"; border.color: "#f58b43"; border.width: 2 }
                Text { anchors.centerIn: parent; text: panel.d.heading===undefined ? "●" : "▲"; color: "#f58b43"; font.pixelSize: 21; rotation: panel.d.heading===undefined?0:panel.d.heading }
            }
            Column {
                anchors.centerIn: parent
                spacing: 12
                visible: viewport.emptyMap
                width: Math.min(360, parent.width - 36)
                Canvas {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 64; height: 56
                    readonly property bool navyTheme: Theme.navy
                    onNavyThemeChanged: requestPaint()
                    onPaint: {
                        const c = getContext("2d")
                        c.clearRect(0, 0, width, height)
                        c.lineWidth = 2
                        c.lineJoin = "round"
                        c.fillStyle = Theme.selection
                        c.strokeStyle = Theme.accent
                        c.beginPath()
                        c.moveTo(5, 13); c.lineTo(23, 6); c.lineTo(41, 13); c.lineTo(59, 6)
                        c.lineTo(59, 43); c.lineTo(41, 50); c.lineTo(23, 43); c.lineTo(5, 50)
                        c.closePath(); c.fill(); c.stroke()
                        c.beginPath()
                        c.moveTo(23, 6); c.lineTo(23, 43)
                        c.moveTo(41, 13); c.lineTo(41, 50)
                        c.stroke()
                    }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "Online map is off"
                    font.pixelSize: 19; font.bold: true; color: Theme.foreground
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: "Vehicle position will appear here when available. You can also browse the map without connecting."
                    font.pixelSize: 13; color: Theme.muted; lineHeight: 1.25
                }
                Button {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: panel.provider === "satellite" ? "Load satellite map" : "Load street map"
                    onClicked: mapPreferences.online = true
                }
            }
            Column {
                visible: !viewport.emptyMap
                anchors.top: parent.top; anchors.right: parent.right; anchors.margins: 8; spacing: 4
                Button { text: "+"; anchors.right: parent.right; width: 38; enabled: panel.zoom < panel.maxZoom; onClicked: panel.zoomAt(panel.zoom+1, 0, 0) }
                Button { text: "−"; anchors.right: parent.right; width: 38; enabled: panel.zoom > 2; onClicked: panel.zoomAt(panel.zoom-1, 0, 0) }
                Button {
                    visible: !panel.planning
                    text: panel.following ? "Follow: On" : "Follow: Off"
                    onClicked: {
                        panel.following = !panel.following
                        if (panel.following) panel.followPosition()
                    }
                    ToolTip.visible: hovered
                    ToolTip.text: panel.following ? "Stop following the vehicle" : "Follow GPS once available"
                }
            }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top
                anchors.topMargin: 8
                visible: !panel.online && !viewport.emptyMap
                width: offlineLabel.implicitWidth + 18
                height: offlineLabel.implicitHeight + 10
                radius: 3
                color: Theme.panel
                Text { id: offlineLabel; anchors.centerIn: parent; text: "Map tiles disabled"; color: Theme.foreground; font.pixelSize: 12 }
            }
            Rectangle {
                visible: panel.online
                anchors.left: parent.left; anchors.bottom: parent.bottom; color: "#e9ffffff"; width: attribution.implicitWidth+12; height: 23
                Text { id: attribution; anchors.centerIn: parent; text: panel.provider === "satellite" ? "Esri, Vantor, Earthstar Geographics, GIS User Community" : "© OpenStreetMap contributors"; font.pixelSize: 11; color: "#223344" }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Qt.openUrlExternally(panel.provider === "satellite" ? "https://goto.arcgisonline.com/maps/World_Imagery" : "https://www.openstreetmap.org/copyright") }
            }
        }
        Text {
            Layout.fillWidth: true
            text: !vehicle.connected ? "Disconnected • No vehicle position" : panel.hasPosition ?
                "LAT  "+Number(panel.d.lat).toFixed(7)+"     LON  "+Number(panel.d.lon).toFixed(7) : "Waiting for 3D GPS fix • No vehicle position"
            color: "#9ba6b3"; font.pixelSize: 11; elide: Text.ElideRight
        }
    }
}
