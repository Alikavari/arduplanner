import QtQuick

Rectangle {
    id: pfd
    color: "#191d22"; border.color: Theme.border; clip: true
    readonly property var d: vehicle.data
    readonly property string downwardRangeLabel: {
        const range = d.rangeDown
        const valid = vehicle.connected && typeof range === "number" && isFinite(range) && range >= 0
        return valid ? "RF ↓ " + range.toFixed(2) + " m" : "RF ↓ —"
    }
    readonly property bool validAtt: vehicle.connected && d.roll !== undefined && d.pitch !== undefined
    readonly property var warnings: vehicle.hudWarnings
    readonly property string warningSignature: warnings.join("\n")
    property int warningIndex: 0
    onWarningSignatureChanged: warningIndex = 0
    Timer {
        interval: 2200
        repeat: true
        running: pfd.visible && pfd.warnings.length > 1
        onTriggered: pfd.warningIndex = (pfd.warningIndex + 1) % pfd.warnings.length
    }
    function fmt(key, digits) { return d[key] === undefined || !isFinite(Number(d[key])) ? "—" : Number(d[key]).toFixed(digits) }
    onDChanged: { if(hud) hud.requestPaint() }
    onDownwardRangeLabelChanged: hud.requestPaint()
    onValidAttChanged: { if(hud) hud.requestPaint() }
    function ekfSourceLabel() {
        if (!vehicle.connected) return "EKF3-—"
        if (d.ekf3_source !== undefined) return "EKF3-" + d.ekf3_source
        if (d.ekf3_source_event !== undefined) return "EKF3-" + d.ekf3_source_event + "*"
        return "EKF3-—"
    }
    Canvas {
        id: hud
        anchors.fill: parent; anchors.margins: 1
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            var c=getContext("2d"), w=width,h=height,cx=w/2,cy=h*.47;
            c.clearRect(0,0,w,h);c.fillStyle="#191d22";c.fillRect(0,0,w,h);
            function line(x1,y1,x2,y2,color,lw){c.strokeStyle=color;c.lineWidth=lw||1;c.beginPath();c.moveTo(x1,y1);c.lineTo(x2,y2);c.stroke();}
            function text(s,x,y,size,color,align,bold){c.fillStyle=color;c.font=(bold?"bold ":"")+size+"px sans-serif";c.textAlign=align||"center";c.textBaseline="middle";c.fillText(s,x,y);}
            var fg="#f3f5ef", muted="#a6b0bd", invalid="#e58888", accent="#ff784e";
            var scale=Math.min(w/95,h/90), tapeW=Math.max(42,Math.min(58,w*.15)), tapeH=h*.39, tapeTop=cy-tapeH/2;
            if(pfd.validAtt){
                c.save();c.translate(cx,cy);c.rotate(-pfd.d.roll*Math.PI/180);
                var dy=pfd.d.pitch*scale, span=Math.max(w,h)*4+Math.abs(dy);
                var sky=c.createLinearGradient(0,dy-h,0,dy);sky.addColorStop(0,"#274a91");sky.addColorStop(1,"#91b9e8");c.fillStyle=sky;c.fillRect(-span,dy-span,2*span,span);
                var ground=c.createLinearGradient(0,dy,0,dy+h);ground.addColorStop(0,"#8da84d");ground.addColorStop(1,"#354c29");c.fillStyle=ground;c.fillRect(-span,dy,2*span,span);
                line(-span,dy,span,dy,fg,1.5);
                for(var p=-40;p<=40;p+=5){if(p===0)continue;var yy=dy-p*scale, half=p%10===0?w*.115:w*.05;line(-half,yy,half,yy,fg,1.2);if(p%10===0){text(Math.abs(p),-half-11,yy,10,fg);text(Math.abs(p),half+11,yy,10,fg);}}
                c.restore();
            }
            // Top compass tape, wrapped headings; no invented heading when unavailable.
            c.fillStyle="rgba(33,52,75,0.82)";c.fillRect(0,0,w,31);
            var heading=pfd.d.heading;
            if(heading!==undefined){var pxPerDeg=w/85;var base=Math.floor(heading/15)*15;for(var k=-4;k<=4;k++){var a=base+k*15,x=cx+(a-heading)*pxPerDeg;line(x,24,x,30,fg);text(((a%360)+360)%360,x,11,10,fg);}}
            c.fillStyle="#17232d";c.fillRect(cx-28,2,56,23);c.strokeStyle=fg;c.lineWidth=1;c.strokeRect(cx-28,2,56,23);text(heading===undefined?"—":("00"+Math.round(heading)%360).slice(-3)+"°",cx,13,13,heading===undefined?invalid:fg,"center",true);
            // Roll scale: fixed arc, moving roll index.
            var r=Math.min(w*.31,h*.29), ry=cy+4;
            c.strokeStyle=pfd.validAtt?fg:muted;c.lineWidth=1.2;c.beginPath();c.arc(cx,ry,r,-Math.PI*5/6,-Math.PI/6);c.stroke();
            for(var deg=-60;deg<=60;deg+=15){var a2=deg*Math.PI/180;var x1=cx+r*Math.sin(a2),y1=ry-r*Math.cos(a2);line(x1,y1,cx+(r-6)*Math.sin(a2),ry-(r-6)*Math.cos(a2),pfd.validAtt?fg:muted);if(deg%30===0)text(Math.abs(deg),cx+(r+12)*Math.sin(a2),ry-(r+12)*Math.cos(a2),9,fg);}
            if(pfd.validAtt){c.save();c.translate(cx,ry);c.rotate(-pfd.d.roll*Math.PI/180);c.fillStyle=accent;c.beginPath();c.moveTo(0,-r+2);c.lineTo(-5,-r+11);c.lineTo(5,-r+11);c.closePath();c.fill();c.restore();}
            // Ground-speed and relative altitude tapes. Never label ground speed as airspeed.
            function tape(x,key,label,step){
                var value=pfd.d[key];text(label,x+tapeW/2,tapeTop-10,10,fg,"center",true);
                c.fillStyle="rgba(32,52,74,0.65)";c.fillRect(x,tapeTop,tapeW,tapeH);c.strokeStyle="#d1dce7";c.lineWidth=1;c.strokeRect(x,tapeTop,tapeW,tapeH);
                c.save();c.beginPath();c.rect(x,tapeTop,tapeW,tapeH);c.clip();
                if(value!==undefined){var spacing=tapeH/6;var b=Math.floor(value/step)*step;for(var n=-4;n<=4;n++){var v=b+n*step,y=cy-(v-value)/step*spacing;line(x+tapeW-7,y,x+tapeW,y,fg);text(v.toFixed(0),x+tapeW/2-3,y,10,fg);}}
                c.restore();c.fillStyle="#192630";c.fillRect(x,cy-12,tapeW,24);c.strokeStyle=fg;c.strokeRect(x,cy-12,tapeW,24);text(pfd.fmt(key,1),x+tapeW/2,cy,12,value===undefined?invalid:fg,"center",true);
            }
            tape(8,"speed","GS m/s",5);tape(w-tapeW-8,"alt","ALT m",5);
            var wing=Math.min(w*.16,65);line(cx-wing,cy,cx-17,cy,accent,2);line(cx+17,cy,cx+wing,cy,accent,2);line(cx-17,cy+10,cx,cy,accent,2);line(cx,cy,cx+17,cy+10,accent,2);
            if(!pfd.validAtt)text("NO ATTITUDE DATA",cx,cy+h*(pfd.warnings.length > 0 ? 0.09 : 0.20),12,invalid,"center",true);
            var state=pfd.d.armed===undefined?"NO VEHICLE":pfd.d.armed?"ARMED":"DISARMED";
            text(state,cx,Math.max(52,cy-h*.15),14, pfd.d.armed===true?"#ffd07a":invalid,"center",true);
            c.fillStyle="rgba(32,37,40,0.75)";c.fillRect(0,h-50,w,50);
            text("Bat "+pfd.fmt("voltage",2)+" V",8,h-34,11,fg,"left",true);
            text(pfd.fmt("battery",0)+"%",8,h-14,11,fg,"left");
            text(pfd.d.mode||"—",w/2,h-39,12,fg,"center",true);
            text("V/S "+pfd.fmt("climb",1)+" m/s",w/2,h-24,10,fg);
            text(pfd.ekfSourceLabel(),w/2,h-9,10,pfd.d.ekf3_source!==undefined?fg:muted,"center",true);
            text("GPS "+(pfd.d.fix===undefined?"—":pfd.d.fix>=3?"FIX":"NO FIX"),w-8,h-39,10,fg,"right",true);
            text(pfd.fmt("sats",0)+" sats",w-8,h-24,10,fg,"right");
            text(pfd.downwardRangeLabel,w-8,h-9,11,fg,"right",true);
        }
    }
    // Current sensor faults persist until fresh health flags clear them.
    // Recent STATUSTEXT warnings are transient, not inferred from missing data.
    Text {
        id: hudWarning
        visible: vehicle.connected && pfd.warnings.length > 0
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.min(parent.height - 54 - height, parent.height * 0.66)
        width: Math.max(100, parent.width * 0.66)
        text: visible ? pfd.warnings[Math.min(pfd.warningIndex,pfd.warnings.length-1)] : ""
        color: "#ff3838"
        style: Text.Outline
        styleColor: "#481b1b"
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        maximumLineCount: 2
        elide: Text.ElideRight
        textFormat: Text.PlainText
        font.pixelSize: Math.max(13,Math.min(20,parent.width * 0.048))
        font.bold: true
        z: 2
    }
    Text {
        anchors.horizontalCenter: hudWarning.horizontalCenter
        anchors.top: hudWarning.bottom
        visible: hudWarning.visible && pfd.warnings.length > 1 && y+height < parent.height-50
        text: (pfd.warningIndex + 1) + "/" + pfd.warnings.length
        color: "#ffdddd"
        style: Text.Outline
        styleColor: "#481b1b"
        font.pixelSize: 10
        z: 2
    }
}
