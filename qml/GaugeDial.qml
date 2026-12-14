import QtQuick

Rectangle {
    id: dial
    required property string label
    required property string unit
    required property real low
    required property real high
    required property real reading
    property bool compass: false
    property int decimals: 1
    readonly property bool validReading: isFinite(reading)
    color: Theme.header
    border.color: Theme.border
    radius: 3
    implicitWidth: 140
    implicitHeight: 140
    onReadingChanged: face.requestPaint()
    onLowChanged: face.requestPaint()
    onHighChanged: face.requestPaint()
    onCompassChanged: face.requestPaint()
    Text {
        anchors.top: parent.top; anchors.topMargin: 5
        anchors.horizontalCenter: parent.horizontalCenter
        text: dial.label; color: "#e3ddd7"; font.pixelSize: 11; font.bold: true
    }
    Canvas {
        id: face
        anchors.fill: parent; anchors.topMargin: 19; anchors.bottomMargin: 27
        anchors.leftMargin: 4; anchors.rightMargin: 4
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onVisibleChanged: if (visible) requestPaint()
        readonly property bool navyTheme: Theme.navy
        onNavyThemeChanged: requestPaint()
        onPaint: {
            var c = getContext("2d")
            c.clearRect(0,0,width,height)
            var side = Math.min(width,height)
            if (side <= 0) return
            c.save()
            c.translate(width/2,height/2)
            c.scale(side/120,side/120)
            c.beginPath(); c.arc(0,0,57,0,Math.PI*2); c.fillStyle="#191b1d"; c.fill()
            c.strokeStyle="#615953"; c.lineWidth=1.5; c.stroke()
            c.font="10px sans-serif"; c.textAlign="center"; c.textBaseline="middle"
            if(dial.compass) {
                // Aircraft stays fixed; compass card rotates opposite to heading.
                if(dial.validReading) {
                    var hdg=((dial.reading%360)+360)%360
                    c.save(); c.rotate(-hdg*Math.PI/180)
                    for(var k=0;k<72;++k) {
                        var angle=k*5*Math.PI/180-Math.PI/2
                        var major=k%6===0, tickEnd=major?43:k%2===0?47:50
                        c.beginPath(); c.moveTo(53*Math.cos(angle),53*Math.sin(angle)); c.lineTo(tickEnd*Math.cos(angle),tickEnd*Math.sin(angle))
                        c.strokeStyle=major?"#f0ede7":"#b0aaa3"; c.lineWidth=major?1.5:0.8; c.stroke()
                        if(major) {
                            var degrees=k*5
                            var mark=degrees===0?"N":degrees===90?"E":degrees===180?"S":degrees===270?"W":String(degrees/10)
                            c.save(); c.translate(35*Math.cos(angle),35*Math.sin(angle)); c.rotate(degrees*Math.PI/180)
                            c.font="bold 11px sans-serif"; c.fillStyle="#f0ede7"; c.fillText(mark,0,0); c.restore()
                        }
                    }
                    c.restore()
                    // Fixed lubber line and aircraft silhouette, like a heading indicator.
                    c.strokeStyle="#efad55"; c.lineWidth=2; c.lineCap="round"
                    c.beginPath(); c.moveTo(0,-57); c.lineTo(0,-48); c.stroke()
                    c.beginPath(); c.moveTo(-2,-50); c.lineTo(0,-46); c.lineTo(2,-50); c.stroke()
                    c.beginPath(); c.moveTo(0,-11); c.lineTo(0,20); c.moveTo(-18,-5); c.lineTo(18,-5); c.moveTo(-7,15); c.lineTo(7,15); c.stroke()
                } else {
                    c.fillStyle="#ef8b8b"; c.fillText("NO DATA",0,0)
                }
            } else {
                var start=135, sweep=270, count=20, majorTick=5
                for(var i=0;i<=count;++i){
                    var a=(start+sweep*i/count)*Math.PI/180
                    var big=i%majorTick===0, r=big?43:48
                    c.beginPath();c.moveTo(53*Math.cos(a),53*Math.sin(a));c.lineTo(r*Math.cos(a),r*Math.sin(a))
                    c.strokeStyle=big?"#d9d4cf":"#817b76";c.lineWidth=big?1.6:0.8;c.stroke()
                    if(big){
                        var v=dial.low+(dial.high-dial.low)*i/count
                        c.fillStyle="#d9d4cf";c.fillText(String(Math.round(v*10)/10),33*Math.cos(a),33*Math.sin(a))
                    }
                }
                if(dial.validReading){
                    var fraction=Math.max(0,Math.min(1,(dial.reading-dial.low)/(dial.high-dial.low)))
                    var needleAngle=(start+sweep*fraction)*Math.PI/180
                    c.save();c.rotate(needleAngle)
                    c.beginPath();c.moveTo(47,0);c.lineTo(-8,-3);c.lineTo(-8,3);c.closePath();c.fillStyle=Theme.accent;c.fill();c.restore()
                    c.beginPath();c.arc(0,0,4,0,2*Math.PI);c.fillStyle="#e4ded8";c.fill()
                } else {
                    c.fillStyle="#ef8b8b";c.fillText("NO DATA",0,0)
                }
            }
            c.restore()
        }
    }
    Text {
        anchors.bottom: parent.bottom; anchors.bottomMargin: 5
        anchors.horizontalCenter: parent.horizontalCenter
        text: dial.validReading ? (dial.compass ? ("00" + ((Math.round(dial.reading)%360+360)%360)).slice(-3) : dial.reading.toFixed(dial.decimals)) + " " + dial.unit : "— " + dial.unit
        color: !dial.validReading ? "#ef8b8b" : !dial.compass && (dial.reading<dial.low || dial.reading>dial.high) ? "#efbf75" : Theme.foreground
        font.pixelSize: 15; font.bold: true
    }
}
