import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "InitialTune.js" as Tune
import "FlightModes.js" as Modes

Rectangle {
    id: page
    objectName: "setupPage"
    color: Theme.header
    required property var backend
    readonly property bool modalOpen: rcCenterDialog.visible || modeWriteConfirm.visible || frameConfirm.visible || rebootConfirm.visible || largeConfirm.visible || hardwareConfirm.visible || motorConfirm.visible
    readonly property var setup: backend.setup
    readonly property var joystick: backend.joystick
    onVisibleChanged: { if (!visible && backend && backend.joystick.opened) backend.joystick.closeDevice(); if (!visible && frameConfirm && frameConfirm.visible) frameConfirm.close(); if (!visible && benchConfirm) benchConfirm.checked=false; if (!visible && rebootConfirm && rebootConfirm.visible) rebootConfirm.close(); if (!visible && largeConfirm && largeConfirm.visible) largeConfirm.close(); if (!visible && hardwareConfirm) hardwareConfirm.close(); if (!visible && motorConfirm) motorConfirm.close(); if (!visible && modeWriteConfirm) modeWriteConfirm.close() }
    onSelectedChanged: { if (selected !== "USB Joystick" && backend && backend.joystick.opened) backend.joystick.closeDevice(); if (scroll && scroll.contentItem) scroll.contentItem.contentY=0; if (selected!=="Frame Type" && frameConfirm && frameConfirm.visible) frameConfirm.close(); if (hardwareConfirm) hardwareConfirm.close(); if (motorConfirm) motorConfirm.close(); if (modeWriteConfirm) modeWriteConfirm.close(); if (rebootConfirm) rebootConfirm.close(); if (largeConfirm) largeConfirm.close() }
    property string selected: "Frame Type"
    readonly property bool radioCenterActive: visible && selected === "Radio Calibration" && setup.radioTrimPhase
    onRadioCenterActiveChanged: { if (rcCenterDialog) { if (radioCenterActive) rcCenterDialog.open(); else rcCenterDialog.close() } }
    AppDialog {
        id: rcCenterDialog
        parent: page
        anchors.centerIn: parent
        width: Math.min(520, page.width-20)
        modal: true
        title: "Center radio sticks"
        closePolicy: Popup.NoAutoClose
        primaryText: "Capture / review trims"
        secondaryText: "Cancel calibration"
        primaryEnabled: page.setup.radioTrimReady
        primaryAction: function() { page.setup.finishRadio() }
        secondaryAction: function() { page.setup.cancel() }
        contentItem: ColumnLayout {
            spacing: 12
            Note { text: "Place Roll, Pitch and Yaw sticks in the CENTER. Move the THROTTLE stick all the way DOWN (minimum throttle). Leave auxiliary switches in their normal safe positions."; font.pixelSize: 15; font.bold: true; color: "#ffd078" }
            Note { text: page.setup.radioMapping }
            Note { text: page.setup.radioTrimReady ? "Ready — capture trims." : page.setup.radioTrimHint; color: page.setup.radioTrimReady ? "#80caa3" : "#ffad76" }
        }
    }
    property var proposal: []
    function invalidateProposal() { proposal=[] }
    function paramValue(name) {
        var rows=backend.parameters.rows
        for (var i=0;i<rows.length;i++) if (rows[i].name===name) return rows[i].value
        return "—"
    }
    // Flight mode configuration shares CONFIG's staged, verified parameter writer.
    readonly property bool modeCopter: backend.connected && [2,3,4,13,14,15,29,35].indexOf(Number(backend.data.vehicle_type)) >= 0
    readonly property var modeRows: {
        var result = {}, rows = backend.parameters.rows
        if (selected !== "Flight Modes") return result
        for (var i=0; i<rows.length; ++i) if (Modes.isModeParam(rows[i].name)) result[rows[i].name] = rows[i]
        return result
    }
    readonly property var modePending: Object.keys(modeRows).map(function(k){return modeRows[k]}).filter(function(r){return r.pending})
    readonly property bool modeOnlyPending: backend.parameters.pendingCount === modePending.length
    readonly property bool modeEditable: visible && selected === "Flight Modes" && modeCopter && backend.canEditParameters && modeOnlyPending
    readonly property bool modePendingValid: modePending.every(function(r){return Modes.allowed(r.name, Number(r.newValue))})
    readonly property int modeChannel: modeRows.FLTMODE_CH ? Number(modeRows.FLTMODE_CH.value) : -1
    readonly property int modePwm: modeCopter && modeChannel>=5 && modeChannel<=15 && backend.data["rc"+modeChannel]!==undefined ? Number(backend.data["rc"+modeChannel]) : 0
    readonly property int modePosition: Modes.position(modePwm)
    AppDialog {
        id: modeWriteConfirm
        parent: page
        anchors.centerIn: parent
        width: Math.min(540,page.width-20)
        modal: true
        title: "Confirm flight mode configuration"
        primaryText: "Write and verify"
        primaryEnabled: page.modeEditable && page.modePendingValid && page.modePending.length>0
        primaryAction: function() { if (backend.parameters.writePending(true)) modeWriteConfirm.close() }
        contentItem: ColumnLayout {
            Note { text: "Remove propellers and isolate motor power. Review the switch assignments. Writes are sequential, not atomic; confirm the actual flight mode on the bench after saving." }
            Repeater {
                model: page.modePending
                delegate: Note { required property var modelData; text: modelData.name+": "+Modes.label(modelData.name,Number(modelData.value))+" → "+Modes.label(modelData.name,Number(modelData.newValue)); color: "#ffd078" }
            }
        }
    }
    component ModeParamCombo: SetupCombo {
        id: modeCombo
        required property string paramName
        readonly property var entry: page.modeRows[paramName]
        readonly property var choices: paramName === "FLTMODE_CH" ? Modes.channels : Modes.modes
        readonly property int chosenCode: entry ? Number(entry.newValue) : -1
        model: choices
        textRole: "label"
        currentIndex: Modes.indexOfCode(choices,chosenCode)
        displayText: currentIndex<0 ? (entry ? "Unknown ("+entry.newValue+")" : "—") : choices[currentIndex].label
        enabled: page.modeEditable && !!entry && entry.editable
        onActivated: function(index) {
            if (!page.modeEditable || index<0 || index>=choices.length || !page.backend.parameters.stage(paramName,String(choices[index].code)))
                currentIndex = Qt.binding(function(){return Modes.indexOfCode(modeCombo.choices,modeCombo.chosenCode)})
        }
    }
    readonly property bool hardwareEditable: available && backend.parameters.complete && !setup.calibrationLocked
    readonly property string batteryPrefix: selected==="Battery Monitor 2" ? "BATT2_" : "BATT_"
    readonly property string batteryDataPrefix: selected==="Battery Monitor 2" ? "battery2_" : "battery1_"
    readonly property var hardwareParams: {
        var result={}, rows=backend.parameters.rows
        for(var i=0;i<rows.length;i++) result[rows[i].name]=rows[i].value
        return result
    }
    function hardwareValue(name) { return hardwareParams[name]===undefined ? "—" : String(hardwareParams[name]) }
    function liveBattery(field) {
        var d=backend.data, v=d[batteryDataPrefix+field]
        if(v===undefined && batteryPrefix==="BATT_") v=d[({voltage:"voltage",current:"current",remaining:"battery"})[field]]
        return v===undefined || !isFinite(Number(v)) ? NaN : Number(v)
    }
    function formatLive(v, digits) { return isFinite(v) ? Number(v).toFixed(digits) : "—" }
    function reviewHardware(name, value) {
        var old=hardwareValue(name), n=Number(value)
        if(!hardwareEditable || old==="—" || String(value).trim()==="" || !isFinite(n) || n===Number(old))return
        hardwareConfirm.paramName=name
        hardwareConfirm.oldValue=Number(old)
        hardwareConfirm.newValue=n
        hardwareConfirm.open()
    }
    function scalePreview(name, measured, reported) {
        var old=Number(hardwareValue(name)), ref=Number(measured)
        if(!isFinite(old)||!isFinite(ref)||!isFinite(reported)||old<=0||ref<=0||reported<=0)return NaN
        return old*ref/reported
    }
    readonly property var batteryFields: [{key:"MONITOR",label:"Monitor type"},{key:"CAPACITY",label:"Capacity (mAh)"},{key:"VOLT_MULT",label:"Voltage multiplier"},{key:"AMP_PERVLT",label:"Amps per volt"},{key:"AMP_OFFSET",label:"Current offset (V)"},{key:"VLT_OFFSET",label:"Voltage offset (V)"},{key:"VOLT_PIN",label:"Voltage pin"},{key:"CURR_PIN",label:"Current pin"}]
    readonly property var servoFunctions: {
        var a=[{value:-1,label:"GPIO"},{value:0,label:"Disabled"},{value:1,label:"RC PassThru"}]
        for(var i=1;i<=12;i++)a.push({value:i<=8?32+i:73+i,label:"Motor "+i})
        for(var j=1;j<=16;j++) {
            a.push({value:50+j,label:"RCIN "+j})
            a.push({value:139+j,label:"RCIN "+j+" Scaled"})
            a.push({value:93+j,label:"Script "+j})
        }
        for(var k=13;k<=32;k++)a.push({value:147+k,label:"Motor "+k})
        var extra={6:"Mount1Yaw",7:"Mount1Pitch",8:"Mount1Roll",9:"Mount1Retract",10:"CameraTrigger",12:"Mount2Yaw",13:"Mount2Pitch",14:"Mount2Roll",15:"Mount2Retract",22:"SprayerPump",23:"SprayerSpinner",27:"Parachute",28:"Gripper",29:"LandingGear",30:"EngineRunEnable",31:"HeliRSC",32:"HeliTailRSC",73:"ThrottleLeft",74:"ThrottleRight",75:"TiltMotorFrontLeft",76:"TiltMotorFrontRight",81:"BoostThrottle",88:"Winch",90:"CameraISO",91:"CameraAperture",92:"CameraFocus",93:"CameraShutterSpeed",120:"NeoPixel1",121:"NeoPixel2",122:"NeoPixel3",123:"NeoPixel4",124:"RateRoll",125:"RatePitch",126:"RateThrust",127:"RateYaw",129:"ProfiLED1",130:"ProfiLED2",131:"ProfiLED3",132:"ProfiLEDClock",133:"Winch Clutch",134:"SERVOn_MIN",135:"SERVOn_TRIM",136:"SERVOn_MAX",138:"Alarm",139:"Alarm Inverted"}
        for(var key in extra)a.push({value:Number(key),label:extra[key]})
        a.sort(function(x,y){return x.value-y.value})
        return a
    }
    function functionLabel(v) { for(var i=0;i<servoFunctions.length;i++)if(servoFunctions[i].value===Number(v))return servoFunctions[i].label; return v==="—"?v:"Function "+v }
    readonly property var servoChannels: {
        var a=[]
        for(var i=1;i<=32;i++)if(hardwareParams["SERVO"+i+"_FUNCTION"]!==undefined)a.push(i)
        return a
    }
    function servoPwm(ch) {
        // Port 0 is the conventional autopilot bank; do not infer other port mappings.
        var v=backend.data["servo_p0_"+ch]
        return v===undefined || Number(v)<=0 ? "—" : String(v)
    }
    readonly property var motorLayout: {
        // (angle clockwise from nose, expected rotation, firmware test order), by motor function number.
        var layouts={"1:0":[[90,"CCW",2],[-90,"CCW",4],[0,"CW",1],[180,"CW",3]],"1:1":[[45,"CCW",1],[-135,"CCW",3],[-45,"CW",4],[135,"CW",2]],"2:0":[[0,"CW",1],[180,"CCW",4],[-120,"CW",5],[60,"CCW",2],[-60,"CCW",6],[120,"CW",3]],"2:1":[[90,"CW",2],[-90,"CCW",5],[-30,"CW",6],[150,"CCW",3],[30,"CCW",1],[-150,"CW",4]],"3:0":[[0,"CW",1],[180,"CW",5],[45,"CCW",2],[135,"CCW",4],[-45,"CCW",8],[-135,"CCW",6],[-90,"CW",7],[90,"CW",3]],"3:1":[[22.5,"CW",1],[-157.5,"CW",5],[67.5,"CCW",2],[157.5,"CCW",4],[-22.5,"CCW",8],[-112.5,"CCW",6],[-67.5,"CW",7],[112.5,"CW",3]]}
        var rows=layouts[currentFrameClass+":"+currentFrameType]||[], result=[]
        for(var i=0;i<rows.length;i++)result.push({motor:i+1,angle:rows[i][0],spin:rows[i][1],order:rows[i][2]})
        return result
    }
    function motorCaption(order) {
        for(var i=0;i<motorLayout.length;i++)if(motorLayout[i].order===order)return "Motor "+motorLayout[i].motor+" · "+motorLayout[i].spin
        return "Direction unverified"
    }
    function compassDeviceType(t) {
        var names={1:"HMC5883 (old)",2:"LSM303D",4:"AK8963",5:"BMM150",6:"LSM9DS1",7:"HMC5883",8:"LIS3MDL",9:"AK09916",10:"IST8310",11:"ICM20948",12:"MMC3416",13:"QMC5883L",14:"MAG3110",15:"SITL",16:"IST8308",17:"RM3100",18:"RM3100 (old)",19:"MMC5983",20:"AK09918",21:"AK09915",22:"QMC5883P",23:"BMM350",24:"IIS2MDC",26:"AF9838",27:"AK09940A"}
        return names[t] || "Type "+t
    }
    function compassRows(rows, complete) {
        var lookup={}, devices={}, ordered=[], seen={}
        for (var i=0;i<rows.length;i++) lookup[rows[i].name]=rows[i].value
        function first(names) {
            for(var k=0;k<names.length;k++) if(lookup[names[k]]!==undefined) return lookup[names[k]]
            return undefined
        }
        function deviceId(v) {
            var n=Number(v)
            return Number.isInteger(n) && n>0 && n<=16777215 ? n : 0
        }
        function yesNo(v) { return v===undefined ? "—" : Number(v)===0 ? "No" : "Yes" }
        function add(d,priority) {
            if(!d || seen[d]) return
            seen[d]=true
            var slot=devices[d], suffix=slot===1?"":String(slot)
            var ext=slot?first([slot===1?"COMPASS_EXTERNAL":"COMPASS_EXTERN"+suffix,"COMPASS"+slot+"_EXTERN"]):undefined
            var orient=slot?first(["COMPASS_ORIENT"+suffix,"COMPASS"+slot+"_ORIENT"]):undefined
            var use=slot?first(["COMPASS_USE"+suffix,"COMPASS"+slot+"_USE"]):undefined
            var busType=d&7, bus=(d>>>3)&31
            var busName=({0:"Unknown",1:"I2C",2:"SPI",3:"CAN",4:"SITL",5:"MSP",6:"Serial",7:"WSPI"})[busType] || String(busType)
            ordered.push({missing:!slot && complete, cells:[priority?String(priority):"—",String(d),busName+" / "+bus,"0x"+((d>>>8)&255).toString(16).toUpperCase(),compassDeviceType((d>>>16)&255),slot?"No":complete?"Yes":"Unknown",yesNo(ext),orient===undefined?"—":String(orient),yesNo(use)]})
        }
        for(var n=1;n<=8;n++) {
            var suffix=n===1?"":String(n)
            var d=deviceId(first(["COMPASS_DEV_ID"+suffix,"COMPASS"+n+"_DEV_ID"]))
            if(d && devices[d]===undefined) devices[d]=n
        }
        for(var rank=1;rank<=3;rank++) add(deviceId(lookup["COMPASS_PRIO"+rank+"_ID"]),rank)
        for(var key in devices) add(Number(key),0)
        return ordered
    }
    readonly property var compassInfo: compassRows(backend.parameters.rows, backend.parameters.complete)
    readonly property var compassHeaders: ["Priority","DevID","Bus / No.","Address","DevType","Missing","External","Orient.","Use"]
    readonly property var compassWidths: [65,110,100,70,125,75,75,65,55]
    readonly property var compassCells: {
        var a=[]
        for(var j=0;j<compassHeaders.length;j++) a.push({label:compassHeaders[j],col:j,header:true,missing:false,row:0})
        for(var i=0;i<compassInfo.length;i++) for(var k=0;k<compassHeaders.length;k++)
            a.push({label:compassInfo[i].cells[k],col:k,header:false,missing:compassInfo[i].missing,row:i+1})
        return a
    }
    function magStatus(v) { return ({0:"Not started",1:"Waiting",2:"Step 1",3:"Step 2",4:"Passed",5:"Failed",6:"Bad orientation",7:"Bad radius"})[v] || "Waiting for report" }
    function setting(name) { return String(paramValue(name)) }
    readonly property bool disarmed: backend.connected && backend.data.armed === false
    onDisarmedChanged: { if (!disarmed && benchConfirm) benchConfirm.checked=false; if (!disarmed && hardwareConfirm) hardwareConfirm.close(); if (!disarmed && motorConfirm) motorConfirm.close() }
    readonly property bool available: disarmed && !setup.busy && !backend.ftp.busy && !backend.parameters.busy && backend.parameters.pendingCount===0
    Connections { target: page.backend.parameters; function onChanged() { page.proposal=[]; if (hardwareConfirm) hardwareConfirm.close(); if (motorConfirm) motorConfirm.close() } }
    readonly property var poses: ["Waiting for controller", "Level", "Left side", "Right side", "Nose down", "Nose up", "On its back"]
    // Explicit, local colors: do not depend on the platform's QML palette.
    // Keep every calibration handler, binding and input validator unchanged.
    // Frame selector mirrors the conventional multicopter subset in the Python UI.
    readonly property var frameClasses: [0,1,2,3,4,5,6,7,12]
    readonly property var frameTypes: [0,1,2,3,4,5,10]
    readonly property var frameClassNames: ["Undefined","Quad","Hexa","Octa","OctaQuad","Y6","Heli","Tri","SingleCopter","CoaxCopter","BiCopter","Heli Dual","DodecaHexa","HeliQuad","Deca","Scripting Matrix","6DoF Scripting","Dynamic Scripting Matrix"]
    readonly property var frameTypeNames: ({0:"Plus",1:"X / Y6A",2:"V",3:"H",4:"V Tail",5:"A Tail",10:"Y6B",11:"Y6F",12:"BetaFlightX",13:"DJIX",14:"ClockwiseX",15:"I",18:"BetaFlightXReversed",19:"Y4"})
    function className(c) { return frameClassNames[c] || (c<0 ? "—" : "Class "+c) }
    function typeName(t) { return frameTypeNames[t] || (t<0 ? "—" : "Type "+t) }
    function allowedTypes(c) {
        switch(c) {case 1:return [0,1,2,3,4,5];case 2:case 12:return [0,1];case 3:case 4:return [0,1,2,3];case 5:return [1,10];default:return []}
    }
    function supportedClass(c) { return c===7 || allowedTypes(c).length>0 }
    readonly property var frameLive: setup.frameSnapshot
    readonly property int currentFrameClass: frameLive.FRAME_CLASS===undefined ? -1 : Number(frameLive.FRAME_CLASS)
    readonly property int currentFrameType: frameLive.FRAME_TYPE===undefined ? -1 : Number(frameLive.FRAME_TYPE)
    readonly property string frameSignature: backend.connected ? currentFrameClass+":"+currentFrameType : "offline"
    property int chosenClass: -1
    property int chosenType: -1
    readonly property bool frameEditable: available && currentFrameClass>=0 && frameTypeNames[currentFrameType]!==undefined && (currentFrameClass===0 || supportedClass(currentFrameClass))
    readonly property bool frameDirty: chosenClass!==currentFrameClass || chosenType!==currentFrameType
    readonly property bool frameValid: supportedClass(chosenClass) && (chosenClass===7 ? chosenType===currentFrameType : allowedTypes(chosenClass).indexOf(chosenType)>=0)
    function revertFrame() { chosenClass=currentFrameClass; chosenType=currentFrameType }
    function chooseFrame(c) {
        if(!frameEditable || !supportedClass(c)) return
        chosenClass=c
        var options=allowedTypes(c)
        if(c===7) chosenType=currentFrameType
        else if(options.indexOf(chosenType)<0) chosenType=options.indexOf(1)>=0?1:options[0]
    }
    onFrameSignatureChanged: { revertFrame(); if(frameConfirm && frameConfirm.visible) frameConfirm.close() }
    onFrameEditableChanged: if(!frameEditable && frameConfirm && frameConfirm.visible) frameConfirm.close()
    Component.onCompleted: revertFrame()
    component FrameShape: Canvas {
        id: shape
        property int frameClass: -1
        property int frameType: 1
        property color ink: "#b0d665"
        onFrameClassChanged: requestPaint()
        onFrameTypeChanged: requestPaint()
        onInkChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            var ctx=getContext("2d")
            ctx.clearRect(0,0,width,height)
            if(width<=1 || height<=1 || frameClass<=0) return
            var side=Math.min(width-10,height-6,104), x=width/2, y=height/2, r=side*.32, rr=side*.09
            ctx.strokeStyle=ink; ctx.fillStyle=ink; ctx.lineWidth=Math.max(2,side*.038)
            ctx.lineCap="round"
            if(frameClass===6) {
                ctx.beginPath();ctx.moveTo(x-r*1.35,y);ctx.lineTo(x+r*1.35,y);ctx.moveTo(x,y-r);ctx.lineTo(x,y+r);ctx.stroke()
                ctx.beginPath();ctx.arc(x,y,rr,0,Math.PI*2);ctx.fill();return
            }
            var count=({1:4,2:6,3:8,4:4,5:3,7:3,12:6})[frameClass]
            if(!count) return
            var offset=(frameType===1 && (count===4 || count===8))?Math.PI/count:count===3?Math.PI:0
            var points=[]
            ctx.beginPath()
            for(var i=0;i<count;++i) {
                var a=2*Math.PI*i/count+offset-Math.PI/2, px=x+r*Math.cos(a), py=y+r*Math.sin(a)
                points.push([px,py]);ctx.moveTo(x,y);ctx.lineTo(px,py)
            }
            ctx.stroke()
            ctx.lineWidth=Math.max(1.5,side*.025)
            for(var j=0;j<points.length;++j) {
                ctx.beginPath();ctx.fillStyle=Theme.row;ctx.arc(points[j][0],points[j][1],rr,0,2*Math.PI);ctx.fill();ctx.stroke()
                if(frameClass===4||frameClass===5||frameClass===12) {
                    ctx.strokeStyle="#83b5d8";ctx.beginPath();ctx.moveTo(points[j][0]-rr,points[j][1]);ctx.lineTo(points[j][0]+rr,points[j][1]);ctx.stroke();ctx.strokeStyle=ink
                }
            }
            ctx.fillStyle=ink;ctx.fillRect(x-side*.065,y-side*.065,side*.13,side*.13)
            ctx.fillStyle=Theme.foreground;ctx.beginPath();ctx.moveTo(x,y-side*.22);ctx.lineTo(x-side*.045,y-side*.12);ctx.lineTo(x+side*.045,y-side*.12);ctx.closePath();ctx.fill()
        }
    }
    AppDialog {
        id: frameConfirm
        parent: page
        anchors.centerIn: parent
        width: Math.min(page.width-30,520)
        modal: true
        title: "Confirm frame change"
        closePolicy: Popup.CloseOnEscape
        property string reviewedSignature: ""
        property int reviewedClass: -1
        property int reviewedType: -1
        onOpened: frameBench.checked=false
        contentItem: ColumnLayout {
            spacing: 10
            Note { text: "This changes motor mixing. Keep the vehicle disarmed, remove all propellers and disconnect motor power."; color: "#efbf75" }
            Note { text: "Current: "+page.className(page.currentFrameClass)+" / "+page.typeName(page.currentFrameType)+"\nSelected: "+page.className(frameConfirm.reviewedClass)+" / "+page.typeName(frameConfirm.reviewedType) }
            Note { text: "Reboot manually after saving. Independently verify frame, motor order, rotation and output assignments before flight." }
            SetupCheck { id: frameBench; Layout.fillWidth: true; text: "I have verified the physical frame and made the bench safe." }
        }
        primaryText: "Save Frame"
        primaryEnabled: frameBench.checked && page.frameEditable && frameConfirm.reviewedSignature===page.frameSignature
        primaryAction: function() {
            var c=frameConfirm.reviewedClass, t=frameConfirm.reviewedType
            frameConfirm.accept()
            page.setup.saveFrame(page.currentFrameClass,page.currentFrameType,c,t,true)
        }
    }
    AppDialog {
        id: rebootConfirm
        parent: page
        anchors.centerIn: parent
        width: Math.min(page.width-30,480)
        modal: true
        closePolicy: Popup.CloseOnEscape
        title: "Reboot flight controller?"
        onAccepted: {
            if(page.available && benchConfirm.checked && page.selected==="Compass" && page.visible) page.setup.rebootController(true)
            benchConfirm.checked=false
        }
        contentItem: Column {
            Note { width: parent.width; text: "The controller will restart and the link will be interrupted. Reconnect and verify the configuration before flight." }
        }
        primaryText: "Reboot FC"
        primaryEnabled: page.available && benchConfirm.checked && !page.setup.calibrationLocked
        primaryAction: function() {
            rebootConfirm.accept()
        }
    }
    AppDialog {
        id: largeConfirm
        parent: page
        anchors.centerIn: parent
        width: Math.min(page.width-30,480)
        modal: true
        closePolicy: Popup.CloseOnEscape
        title: "Confirm true heading"
        onAccepted: {
            if(page.available && benchConfirm.checked && page.selected==="Compass" && page.visible && trueHeading.acceptableInput && trueHeading.text.length>0) page.setup.startLargeCompass(Number(trueHeading.text),true)
            benchConfirm.checked=false
        }
        contentItem: Column {
            Note { width: parent.width; text: "Calibrate using true heading "+trueHeading.text+"°? Confirm the heading was independently measured and the compass orientation is correct." }
        }
        primaryText: "Start calibration"
        primaryEnabled: page.available && benchConfirm.checked && !page.setup.calibrationLocked
        primaryAction: function() {
            largeConfirm.accept()
        }
    }
    AppDialog {
        id: hardwareConfirm
        parent: page
        anchors.centerIn: parent
        width: Math.min(page.width-30,520)
        modal: true
        closePolicy: Popup.CloseOnEscape
        title: "Confirm hardware parameter"
        property string paramName: ""
        property real oldValue: 0
        property real newValue: 0
        onOpened: hardwareSafe.checked=false
        contentItem: ColumnLayout {
            Note { text: hardwareConfirm.paramName+"\nCurrent: "+hardwareConfirm.oldValue+"   →   Proposed: "+hardwareConfirm.newValue }
            Note { text: "This changes persistent flight-controller configuration. Incorrect settings can affect outputs or battery failsafe. Verify readings and configuration after saving."; color: "#efbf75" }
            SetupCheck { id: hardwareSafe; Layout.fillWidth: true; text: "Vehicle disarmed, propellers removed, motor power isolated; I reviewed this change." }
        }
        primaryText: "Write and verify"
        primaryEnabled: hardwareSafe.checked && page.hardwareEditable && page.visible
        primaryAction: function() {
            var n=hardwareConfirm.paramName, a=hardwareConfirm.oldValue, b=hardwareConfirm.newValue
            hardwareConfirm.accept()
            page.setup.saveHardware(n,a,b,true)
        }
    }
    AppDialog {
        id: motorConfirm
        parent: page
        anchors.centerIn: parent
        width: Math.min(page.width-30,520)
        modal: true
        closePolicy: Popup.CloseOnEscape
        title: "Confirm individual motor test"
        property int motor: 0
        property int speed: 0
        property int duration: 0
        property int frameClass: -1
        property int frameType: -1
        onOpened: motorSafe.checked=false
        contentItem: ColumnLayout {
            Note { text: "Test letter "+String.fromCharCode(64+motorConfirm.motor)+" at "+motorConfirm.speed+"% for "+motorConfirm.duration+" s. The motor can start immediately."; color: "#ffb4ad" }
            Note { text: "Remove EVERY propeller, secure the vehicle, keep people clear, and keep a physical power disconnect within reach. Stop is best effort, not an emergency interlock." }
            SetupCheck { id: motorSafe; Layout.fillWidth: true; text: "All propellers removed; frame rebooted if changed; motor wiring checked; safe test area." }
        }
        primaryText: "Start motor test"
        primaryEnabled: motorSafe.checked && page.hardwareEditable && page.visible && page.selected==="Motor Test" && motorConfirm.frameClass===page.currentFrameClass && motorConfirm.frameType===page.currentFrameType
        primaryAction: function() {
            var a=motorConfirm.motor,b=motorConfirm.speed,c=motorConfirm.duration,d=motorConfirm.frameClass,e=motorConfirm.frameType
            motorConfirm.accept()
            page.setup.startMotor(a,b,c,d,e,true)
        }
    }
    component SetupLabel: Label {
        color: enabled ? Theme.foreground : Theme.muted
    }
    component SetupField: TextField {
        id: field
        implicitHeight: 34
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
    component SetupCombo: ComboBox {
        id: combo
        implicitHeight: 34
        palette.window: Theme.panel
        palette.windowText: Theme.foreground
        palette.base: Theme.base
        palette.text: Theme.foreground
        palette.button: Theme.button
        palette.buttonText: Theme.foreground
        palette.light: Theme.light
        palette.midlight: Theme.midlight
        palette.mid: Theme.mid
        palette.dark: Theme.outline
        palette.highlight: Theme.highlight
        palette.highlightedText: "#ffffff"
        contentItem: Text {
            leftPadding: 8
            rightPadding: combo.indicator ? combo.indicator.width + combo.spacing : 8
            text: combo.displayText
            font: combo.font
            color: combo.enabled ? Theme.foreground : Theme.muted
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: 3
            color: !combo.enabled ? Theme.row : combo.down ? Theme.midlight : combo.hovered ? Theme.light : Theme.button
            border.color: combo.activeFocus ? Theme.accent : Theme.outline
            border.width: combo.activeFocus ? 2 : 1
        }
    }
    component SetupSpin: SpinBox {
        implicitHeight: 34
        palette.window: Theme.panel
        palette.windowText: Theme.foreground
        palette.base: Theme.base
        palette.text: Theme.foreground
        palette.button: Theme.button
        palette.buttonText: Theme.foreground
        palette.light: Theme.light
        palette.midlight: Theme.midlight
        palette.mid: Theme.mid
        palette.dark: Theme.outline
        palette.highlight: Theme.highlight
        palette.highlightedText: "#ffffff"
    }
    component SetupCheck: CheckBox {
        id: check
        spacing: 9
        palette.windowText: Theme.foreground
        palette.text: Theme.foreground
        palette.base: Theme.base
        palette.button: Theme.button
        palette.buttonText: Theme.foreground
        palette.light: Theme.light
        palette.midlight: Theme.midlight
        palette.mid: Theme.mid
        palette.dark: Theme.outline
        palette.highlight: Theme.highlight
        palette.highlightedText: "#ffffff"
        indicator: Rectangle {
            implicitWidth: 20
            implicitHeight: 20
            x: check.leftPadding
            y: (check.height - height) / 2
            radius: 3
            color: check.checked ? Theme.accent : Theme.base
            border.color: check.activeFocus ? Theme.accent : Theme.outline
            border.width: check.activeFocus ? 2 : 1
            Text {
                anchors.centerIn: parent
                text: "✓"
                color: Theme.ink
                font.pixelSize: 16
                font.bold: true
                visible: check.checked
            }
        }
        contentItem: Text {
            text: check.text
            font: check.font
            color: check.enabled ? Theme.foreground : Theme.muted
            leftPadding: check.indicator.width + check.spacing
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.WordWrap
        }
    }
    component RcInputBar: Item {
        id: meter
        property int pwm: 0
        property int low: 0
        property int high: 0
        property int trim: 0
        implicitWidth: 180
        implicitHeight: 22
        function position(v) {return Math.max(0,Math.min(1,(v-800)/1400))}
        Rectangle { anchors.fill: parent; color: "#151c24"; border.color: "#7b8995"; radius: 3 }
        Rectangle { x: 2; y: 2; height: Math.max(0,parent.height-4); width: Math.max(0,(parent.width-4)*meter.position(meter.pwm)); color: "#42bd83"; radius: 2; visible: meter.pwm>0 }
        Rectangle { x: 2+(parent.width-4)*0.5; width: 1; height: parent.height; color: "#aab7c6" }
        Rectangle { visible: meter.low>0; x: Math.min(parent.width-2,2+(parent.width-4)*meter.position(meter.low)); width: 2; height: parent.height; color: "#ffb35b" }
        Rectangle { visible: meter.high>0; x: Math.min(parent.width-2,2+(parent.width-4)*meter.position(meter.high)); width: 2; height: parent.height; color: "#ffb35b" }
        Rectangle { visible: meter.trim>0; x: Math.min(parent.width-2,2+(parent.width-4)*meter.position(meter.trim)); width: 2; height: parent.height; color: "#f4f6fa" }
    }
    component SetupProgress: ProgressBar {
        palette.base: Theme.base
        palette.mid: Theme.mid
        palette.dark: Theme.outline
        palette.highlight: Theme.accent
    }
    component SetupButton: Button {
        id: b
        implicitHeight: 34
        background: Rectangle { radius: 3; color: b.enabled ? (b.highlighted ? Theme.accent : b.hovered ? Theme.light : Theme.button) : Theme.row; border.color: b.activeFocus ? Theme.accent : Theme.border }
        contentItem: Text { text: b.text; font: b.font; color: !b.enabled ? Theme.disabled : b.highlighted ? Theme.ink : Theme.foreground; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
    }
    component Note: SetupLabel { color: "#e1d8d1"; wrapMode: Text.WordWrap; Layout.fillWidth: true; textFormat: Text.PlainText }
    RowLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 10
        Rectangle {
            Layout.preferredWidth: 205
            Layout.fillHeight: true
            color: Theme.panel
            ScrollView {
                id: setupNav
                anchors.fill: parent
                anchors.margins: 8
                clip: true
                contentWidth: availableWidth
                ColumnLayout {
                width: setupNav.availableWidth
                SetupLabel { text: "MANDATORY HARDWARE"; color: Theme.muted; font.bold: true }
                Repeater {
                    model: ["Frame Type","Initial Tune Parameters","Accel Calibration","Compass","Radio Calibration","Flight Modes","Servo Output","USB Joystick"]
                    delegate: SetupButton { required property string modelData; Layout.fillWidth: true; text: modelData; highlighted: page.selected===modelData; enabled: !page.setup.busy || highlighted; onClicked: { page.selected=modelData; benchConfirm.checked=false } }
                }
                SetupLabel { text: "OPTIONAL HARDWARE"; color: Theme.muted; font.bold: true; Layout.topMargin: 8 }
                Repeater {
                    model: ["Battery Monitor","Battery Monitor 2","Motor Test"]
                    delegate: SetupButton { required property string modelData; Layout.fillWidth: true; text: modelData; highlighted: page.selected===modelData; enabled: !page.setup.busy || highlighted; onClicked: page.selected=modelData }
                }
                }
            }
        }
        ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth
            ColumnLayout {
                width: scroll.availableWidth-8
                spacing: 10
                SetupLabel { text: page.selected; font.pixelSize: 24; font.bold: true; color: Theme.foreground }
                RowLayout {
                    visible: page.selected !== "USB Joystick" && backend.connected && !backend.parameters.complete
                    Layout.fillWidth: true
                    Note { text: backend.parameters.status; color: Theme.muted }
                    SetupButton { text: "Retry read"; visible: !backend.parameters.busy; enabled: backend.canRefreshParameters; onClicked: backend.refreshParameters() }
                    SetupButton { text: "Cancel read"; visible: backend.parameters.busy && !backend.parameters.writing; onClicked: backend.parameters.cancel() }
                }
                SetupProgress {
                    visible: page.selected !== "USB Joystick" && backend.parameters.busy && !backend.parameters.writing
                    Layout.fillWidth: true
                    from: 0; to: Math.max(1,backend.parameters.total); value: backend.parameters.received
                    indeterminate: backend.parameters.total === 0
                }
                Note { visible: page.selected!=="Initial Tune Parameters" && page.selected!=="Frame Type" && page.selected!=="Motor Test"; text: "Before calibration or reboot: remove propellers, isolate motor power and verify the vehicle is safely on the ground."; color: "#efbf75" }
                Note { text: page.setup.status; color: "#ffad76"; visible: page.selected!=="Frame Type" || text.indexOf("Frame")>=0 || text.indexOf("frame")>=0 }
                ColumnLayout {
                    visible: page.selected==="Frame Type"
                    Layout.fillWidth: true
                    Layout.maximumWidth: 1000
                    Note { text: "Choose the physical frame class and mixing type. Illustrations show geometry only — not motor numbering or rotation." }
                    Note {
                        text: page.currentFrameClass<0 ? "Waiting for complete live ArduCopter frame parameters. They are read automatically when the link is ready." :
                            "Vehicle: "+page.className(page.currentFrameClass)+" / "+page.typeName(page.currentFrameType)+(page.frameDirty ? "   |   Selected: "+page.className(page.chosenClass)+" / "+page.typeName(page.chosenType):"")
                        color: "#ffad76"
                    }
                    Note { visible: page.currentFrameClass>=0 && !page.frameEditable && !page.setup.busy; text: "Frame editing requires a supported conventional multicopter, a complete snapshot, an idle link and a disarmed vehicle." }
                    SetupLabel { text: "Frame Class"; font.bold: true }
                    GridLayout {
                        id: classGrid
                        Layout.fillWidth: true
                        columns: width>=760?5:width>=500?4:3
                        columnSpacing: 6; rowSpacing: 6
                        Repeater {
                            model: page.frameClasses
                            delegate: Button {
                                id: tile
                                required property int modelData
                                Layout.fillWidth: true
                                Layout.preferredWidth: 130
                                Layout.preferredHeight: 112
                                enabled: page.frameEditable && page.supportedClass(modelData)
                                text: page.className(modelData)
                                hoverEnabled: true
                                padding: 5
                                background: Rectangle {
                                    radius: 4
                                    color: tile.modelData===page.chosenClass ? "#3c5031" : tile.hovered ? Theme.light : Theme.alternate
                                    border.color: tile.activeFocus ? Theme.accent : tile.modelData===page.chosenClass ? "#a5ce55" : Theme.mid
                                    border.width: tile.activeFocus || tile.modelData===page.chosenClass ? 2 : 1
                                }
                                contentItem: ColumnLayout {
                                    spacing: 2
                                    FrameShape { Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight: 50; frameClass: tile.modelData; frameType: 1; ink: tile.enabled || tile.modelData===page.currentFrameClass ? "#b0d665" : Theme.disabled }
                                    Text { Layout.fillWidth: true; text: tile.text; horizontalAlignment: Text.AlignHCenter; color: tile.enabled || tile.modelData===page.currentFrameClass ? Theme.foreground : Theme.muted; elide: Text.ElideRight; font.bold: tile.modelData===page.chosenClass }
                                }
                                onClicked: page.chooseFrame(modelData)
                            }
                        }
                    }
                    SetupLabel { text: "Frame Type"; font.bold: true }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: width>=500?4:2
                        columnSpacing: 6; rowSpacing: 6
                        Repeater {
                            model: page.frameTypes
                            delegate: SetupButton {
                                required property int modelData
                                Layout.fillWidth: true
                                text: page.typeName(modelData)
                                enabled: page.frameEditable && page.allowedTypes(page.chosenClass).indexOf(modelData)>=0
                                highlighted: modelData===page.chosenType
                                onClicked: page.chosenType=modelData
                            }
                        }
                    }
                    Note { visible: page.chosenClass===7; text: "Tri ignores FRAME_TYPE; its current value is preserved." }
                    Rectangle {
                        Layout.fillWidth: true; implicitHeight: 112
                        radius: 4; color: Theme.alternate; border.color: Theme.mid
                        RowLayout {
                            anchors.fill: parent; anchors.margins: 8; spacing: 12
                            FrameShape {
                                Layout.preferredWidth: 110; Layout.fillHeight: true
                                visible: page.chosenClass>=1 && (page.chosenType===0 || page.chosenType===1 || page.chosenClass===7 || page.chosenClass===6)
                                frameClass: page.chosenClass; frameType: page.chosenType
                            }
                            Note { text: page.className(page.chosenClass)+" / "+page.typeName(page.chosenType)+"\n"+(page.chosenClass<0 ? "No live frame selected" : page.chosenType>1 && page.chosenClass!==7 ? "See official motor layout" : "Geometry preview only") }
                        }
                    }
                    Flow {
                        Layout.fillWidth: true; spacing: 6
                        SetupButton {
                            text: "Save Frame"; highlighted: true
                            enabled: page.frameEditable && page.frameDirty && page.frameValid
                            onClicked: {
                                frameConfirm.reviewedSignature=page.frameSignature
                                frameConfirm.reviewedClass=page.chosenClass; frameConfirm.reviewedType=page.chosenType
                                frameConfirm.open()
                            }
                        }
                        SetupButton { text: "Revert"; enabled: page.frameDirty && !page.setup.busy; onClicked: page.revertFrame() }
                        SetupButton { text: "Refresh Params"; enabled: backend.canRefreshParameters; onClicked: page.backend.refreshParameters() }
                        SetupButton { text: "Official motor diagrams"; onClicked: Qt.openUrlExternally("https://ardupilot.org/copter/docs/connect-escs-and-motors.html") }
                    }
                    Note { text: "Reboot required after changing frame. Verify motor order, rotation and output assignments against official ArduPilot diagrams before flight."; color: "#efbf75" }
                }
                ColumnLayout {
                    visible: page.selected==="Initial Tune Parameters"
                    Layout.fillWidth: true
                    Note { text: "Conventional ArduCopter calculator • review only. Values are estimates, not a validated tune. No settings are sent." }
                    GridLayout {
                        columns: 2
                        Layout.fillWidth: true
                        columnSpacing: 16
                        rowSpacing: 8
                        SetupLabel { text: "Battery chemistry" }
                        SetupCombo {
                            id: chemistry
                            Layout.fillWidth: true
                            Layout.maximumWidth: 320
                            model: ["LiPo", "LiPoHV", "LiIon", "Custom"]
                            onActivated: {
                                if (currentIndex<3) {
                                    maxV.text=["4.2","4.35","4.1"][currentIndex]
                                    minV.text=["3.3","3.3","2.8"][currentIndex]
                                }
                                page.invalidateProposal()
                            }
                        }
                        SetupLabel { text: "Propeller (in)" }
                        SetupField { id: prop; text: "9"; Layout.fillWidth: true; Layout.maximumWidth: 320; onTextEdited: page.invalidateProposal(); validator: DoubleValidator { bottom: 2; top: 40; locale: "C" } }
                        SetupLabel { text: "Cells" }
                        SetupSpin { id: cells; from: 1; to: 24; value: 4; editable: true; onValueChanged: page.invalidateProposal() }
                        SetupLabel { text: "Max V/cell" }
                        SetupField { id: maxV; text: "4.2"; Layout.fillWidth: true; Layout.maximumWidth: 320; onTextEdited: { chemistry.currentIndex=3; page.invalidateProposal() } }
                        SetupLabel { text: "Min V/cell" }
                        SetupField { id: minV; text: "3.3"; Layout.fillWidth: true; Layout.maximumWidth: 320; onTextEdited: { chemistry.currentIndex=3; page.invalidateProposal() } }
                    }
                    SetupCheck { id: flameEsc; text: "T-Motor Flame ESC preset"; onToggled: page.invalidateProposal() }
                    SetupCheck { id: optionalPresets; Layout.fillWidth: true; text: "Include optional failsafe / fence estimates (review only)"; onToggled: page.invalidateProposal() }
                    RowLayout {
                        SetupButton { text: "Read current parameters"; enabled: backend.canRefreshParameters; onClicked: backend.refreshParameters() }
                        SetupButton { text: "Calculate preview"; highlighted: true; enabled: !backend.parameters.busy; onClicked: page.proposal=Tune.calculate(Number(prop.text),cells.value,Number(maxV.text),Number(minV.text),backend.parameters.rows,flameEsc.checked,optionalPresets.checked) }
                        SetupLabel { text: backend.parameters.status; color: Theme.muted; Layout.fillWidth: true; elide: Text.ElideRight }
                    }
                    Note { visible: page.proposal.length===0; text: "Enter valid battery and propeller values, then calculate. Read current parameters for comparison." }
                    RowLayout {
                        visible: page.proposal.length>0
                        Layout.fillWidth: true
                        SetupLabel { text: "Parameter"; font.bold: true; Layout.fillWidth: true }
                        SetupLabel { text: "Vehicle"; font.bold: true; Layout.preferredWidth: 125 }
                        SetupLabel { text: "Suggested"; font.bold: true; Layout.preferredWidth: 90 }
                    }
                    Repeater {
                        model: page.proposal
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true; implicitHeight: 30; color: Theme.alternate
                            RowLayout { anchors.fill: parent; anchors.margins: 5
                                SetupLabel { text: modelData.name; Layout.fillWidth: true }
                                SetupLabel { text: modelData.current; Layout.preferredWidth: 125 }
                                SetupLabel { text: String(modelData.proposed); color: "#ffad76"; Layout.preferredWidth: 90 }
                            }
                        }
                    }
                }
                ColumnLayout {
                    visible: page.selected==="Accel Calibration" || page.selected==="Compass"
                    Layout.fillWidth: true
                    Note { text: page.setup.calibrationLocked ? "Previous operation outcome uncertain. Verify the controller and restart ArduPlanner before retrying." : !page.disarmed ? "Connect a disarmed vehicle to enable calibration and reboot." : "Calibration and reboot are available in normal startup, including automatic connections." }
                    SetupCheck { id: benchConfirm; Layout.fillWidth: true; text: "Propellers removed; motor power isolated; vehicle safely on the ground"; enabled: !page.setup.busy }
                    RowLayout {
                        visible: page.selected==="Accel Calibration"
                        SetupButton { text: "Calibrate Accel"; highlighted: true; enabled: page.available && !page.setup.calibrationLocked && benchConfirm.checked; onClicked: {page.setup.startAccel(true);benchConfirm.checked=false} }
                        SetupButton { text: "Calibrate Level"; enabled: page.available && !page.setup.calibrationLocked && benchConfirm.checked; onClicked: {page.setup.startLevel(true);benchConfirm.checked=false} }
                        SetupButton { text: "Simple Accel Cal"; enabled: page.available && !page.setup.calibrationLocked && benchConfirm.checked; onClicked: {page.setup.startSimple(true);benchConfirm.checked=false} }
                        SetupButton { text: "Stop locally"; enabled: page.setup.operation==="Accelerometer" || page.setup.operation==="Level" || page.setup.operation==="Simple accel"; onClicked: page.setup.cancel() }
                    }
                    Note { visible: page.selected==="Accel Calibration"; text: "Set AHRS_ORIENTATION correctly first. Keep the vehicle stationary at each requested position. Stopping locally does not guarantee cancellation on the controller." }
                    SetupLabel { visible: page.selected==="Accel Calibration" && page.setup.operation==="Accelerometer"; text: page.poses[page.setup.position]; color: "#ffad76"; font.pixelSize: 26 }
                    SetupButton { visible: page.selected==="Accel Calibration" && page.setup.operation==="Accelerometer"; enabled: page.setup.position>0 && page.disarmed; text: "Vehicle stationary — confirm position"; onClicked: page.setup.confirmPosition() }
                    ColumnLayout {
                        visible: page.selected==="Accel Calibration" && page.setup.operation==="Accelerometer"
                        Layout.fillWidth: true
                        SetupProgress { from: 0; to: 6; value: page.setup.confirmedCount; Layout.fillWidth: true }
                        SetupLabel { text: page.setup.confirmedCount + " / 6 orientations confirmed" }
                    }
                    ColumnLayout {
                        visible: page.selected==="Compass"
                        Layout.fillWidth: true
                        SetupLabel { text: "Compass Priority"; font.bold: true; font.pixelSize: 18 }
                        RowLayout {
                            Layout.fillWidth: true
                            SetupButton { text: "Refresh compass parameters"; enabled: backend.canRefreshParameters; onClicked: backend.refreshParameters() }
                            Note { text: backend.parameters.status }
                        }
                        Note { text: "Detected devices and configured priorities. Device settings are read-only; Missing is conclusive only after a complete parameter download." }
                        Note { visible: page.compassInfo.length===0; text: "No compass device IDs received. Refresh compass parameters." }
                        Flickable {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.min(290, compassGrid.implicitHeight+12)
                            contentWidth: compassGrid.implicitWidth
                            contentHeight: compassGrid.implicitHeight
                            clip: true
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }
                            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                            GridLayout {
                                id: compassGrid
                                columns: 9
                                columnSpacing: 1
                                rowSpacing: 1
                                Repeater {
                                    model: page.compassCells
                                    delegate: Rectangle {
                                        required property var modelData
                                        Layout.preferredWidth: page.compassWidths[modelData.col]
                                        Layout.preferredHeight: 31
                                        color: modelData.header ? Theme.border : modelData.missing ? "#492d2b" : modelData.row%2 ? Theme.alternate : Theme.panel
                                        SetupLabel {
                                            anchors.fill: parent
                                            anchors.margins: 4
                                            text: modelData.label
                                            font.bold: modelData.header
                                            color: modelData.missing ? "#ffb4ad" : Theme.foreground
                                            verticalAlignment: Text.AlignVCenter
                                            horizontalAlignment: Text.AlignHCenter
                                            elide: Text.ElideRight
                                        }
                                    }
                                }
                            }
                        }
                        Note { text: "Learn: "+page.setting("COMPASS_LEARN")+"  |  Fitness limit: "+page.setting("COMPASS_CAL_FIT")+"  |  Declination (rad): "+page.setting("COMPASS_DEC")+"  |  Auto rotation: "+page.setting("COMPASS_AUTO_ROT") }
                        Note { visible: page.compassInfo.some(function(d){return d.missing}); text: "A configured compass is missing. Check hardware and priority settings before calibration."; color: "#ffb4ad" }
                        SetupLabel { text: "Onboard Mag Calibration"; font.bold: true; font.pixelSize: 18 }
                        Flow {
                            Layout.fillWidth: true
                            Layout.preferredHeight: implicitHeight
                            spacing: 6
                            SetupButton { text: "Start"; highlighted: true; enabled: page.available && !page.setup.calibrationLocked && benchConfirm.checked; onClicked: {page.setup.startCompass(true);benchConfirm.checked=false} }
                            SetupButton { text: "Accept and save"; enabled: page.setup.canAccept && page.disarmed; onClicked: page.setup.acceptCompass() }
                            SetupButton { text: "Cancel"; enabled: page.setup.canCancelCompass && page.disarmed; onClicked: page.setup.cancel() }
                            SetupButton { text: "Reboot FC"; enabled: page.available && !page.setup.calibrationLocked && benchConfirm.checked; onClicked: rebootConfirm.open() }
                        }
                        Note { text: "Rotate slowly through all orientations, away from metal or magnetic interference. Review each result, accept to save, then reboot and verify heading." }
                        Repeater {
                            model: page.selected==="Compass" ? page.setup.compasses : []
                            delegate: ColumnLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                RowLayout {
                                    Layout.fillWidth: true
                                    SetupLabel { text: "Compass "+modelData.id }
                                    SetupProgress { from: 0; to: 100; value: modelData.progress; Layout.fillWidth: true }
                                    SetupLabel { text: modelData.progress+"% | "+page.magStatus(modelData.result)+(modelData.saved?" / Saved":""); color: modelData.saved?"#80caa3":modelData.result>=5?"#ffb4ad":Theme.foreground }
                                }
                                Note { visible: modelData.result>=0; text: "Fitness: "+Number(modelData.fitness).toFixed(2)+" | Offsets X/Y/Z: "+[modelData.offsetX,modelData.offsetY,modelData.offsetZ].map(function(v){return Number(v).toFixed(2)}).join(" / ") }
                            }
                        }
                        SetupLabel { text: "Large Vehicle MagCal"; font.bold: true; font.pixelSize: 18 }
                        Note { text: "Requires a fresh 3D GPS fix, correct compass orientation and independently verified true (not magnetic) heading. Keep the vehicle stationary." }
                        RowLayout {
                            Layout.fillWidth: true
                            SetupLabel { text: "True heading (°)" }
                            SetupField { id: trueHeading; placeholderText: "0–359.9"; Layout.preferredWidth: 130; validator: DoubleValidator { bottom: 0; top: 359.999; decimals: 3; notation: DoubleValidator.StandardNotation; locale: "C" } }
                            SetupButton { text: "Large Vehicle MagCal"; enabled: page.available && !page.setup.calibrationLocked && benchConfirm.checked && Number(backend.data.fix)>=3 && trueHeading.acceptableInput && trueHeading.text.length>0; onClicked: largeConfirm.open() }
                        }
                        Note { text: Number(backend.data.fix)>=3 ? "GPS: 3D fix reported" : "Waiting for 3D GPS fix"; color: Number(backend.data.fix)>=3?"#80caa3":"#efbf75" }
                    }

                }
                ColumnLayout {
                    visible: page.selected==="Radio Calibration"
                    Layout.fillWidth: true
                    Note { text: "Receiver input only. Capture stick and switch endpoints, then center sticks with throttle low before capturing trims. Channel mapping is read from the vehicle. No RC parameters are written." }
                    Note { text: page.setup.radioMapping; color: "#ffad76" }
                    SetupButton { text: "Read channel mapping"; enabled: backend.canRefreshParameters; onClicked: backend.refreshParameters() }
                    RowLayout {
                        SetupButton { text: "Capture endpoints"; highlighted: true; enabled: page.available && backend.parameters.complete; onClicked: page.setup.startRadio() }
                        SetupButton { text: "Next: center sticks"; enabled: page.setup.radioCapturing && !page.setup.radioTrimPhase; onClicked: page.setup.finishRange() }
                        SetupButton { text: "Review trims"; enabled: page.setup.radioTrimReady; onClicked: page.setup.finishRadio() }
                        SetupButton { text: "Cancel"; enabled: page.setup.radioCapturing; onClicked: page.setup.cancel() }
                    }
                    Note { visible: page.setup.radioTrimPhase; text: "CENTER roll/pitch/yaw — THROTTLE FULLY DOWN. " + (page.setup.radioTrimReady ? "Ready." : page.setup.radioTrimHint); color: "#ffd078"; font.bold: true }
                    Note { text: "Green: live input   •   Orange markers: captured endpoints   •   White: trim" }
                    Repeater {
                        model: page.selected==="Radio Calibration" ? page.setup.radio : []
                        delegate: RowLayout {
                            required property var modelData
                            SetupLabel { text: "CH"+modelData.channel; Layout.preferredWidth: 45 }
                            RcInputBar { pwm: modelData.pwm; low: modelData.min; high: modelData.max; trim: modelData.trim; Layout.fillWidth: true }
                            SetupLabel { text: modelData.pwm || "—"; Layout.preferredWidth: 45 }
                            SetupLabel { text: "Min "+(modelData.min||"—")+"  Max "+(modelData.max||"—")+"  Trim "+(modelData.trim||"—"); color: modelData.valid ? "#80caa3" : Theme.muted; Layout.preferredWidth: 245 }
                        }
                    }
                }
                ColumnLayout {
                    visible: page.selected==="Flight Modes"
                    Layout.fillWidth: true
                    Layout.maximumWidth: 1000
                    Note { text: "Configure the six ArduCopter RC switch positions. This page edits switch assignments, not the active flight mode. Some modes require specific sensors or firmware features." }
                    Note { visible: !page.modeCopter; text: "Connect an ArduCopter vehicle (Plane / Rover are not supported here)."; color: "#ffd078" }
                    Note { visible: !backend.parameters.complete; text: "The controller configuration is read automatically when the link is ready."; color: "#ffd078" }
                    Note { visible: !page.modeOnlyPending; text: "Other parameter edits are pending. Review or discard them in CONFIG before using this page."; color: "#ffd078" }
                    Note { visible: !page.modePendingValid; text: "Unsupported staged value. Correct it here or discard pending changes."; color: "#ff8888" }
                    RowLayout {
                        SetupButton { text: "Refresh Params"; enabled: backend.canRefreshParameters; onClicked: backend.refreshParameters() }
                        SetupButton { text: "Save Modes ("+page.modePending.length+")"; highlighted: true; enabled: page.modeEditable && page.modePendingValid && page.modePending.length>0; onClicked: modeWriteConfirm.open() }
                        SetupButton { text: "Discard pending"; enabled: page.modeOnlyPending && page.modePending.length>0 && !backend.parameters.busy; onClicked: backend.parameters.discard() }
                    }
                    Note { text: backend.parameters.status; color: "#ffad76" }
                    RowLayout {
                        Layout.fillWidth: true
                        SetupLabel { text: "Flight mode channel"; font.bold: true }
                        ModeParamCombo { paramName: "FLTMODE_CH"; Layout.preferredWidth: 180 }
                        Item { Layout.fillWidth: true }
                        SetupLabel { text: "Current mode: "+(backend.connected ? backend.data.mode || "—" : "—"); color: "#80caa3"; font.bold: true }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        SetupLabel { text: page.modeChannel===0 ? "RC mode switch disabled" : page.modeChannel>=5 ? "CH"+page.modeChannel+" PWM" : "RC PWM"; Layout.preferredWidth: 155 }
                        RcInputBar { Layout.fillWidth: true; pwm: page.modePosition>0 ? page.modePwm : 0 }
                        SetupLabel { text: page.modePosition>0 ? page.modePwm+" µs • Position "+page.modePosition : "—"; Layout.preferredWidth: 145 }
                    }
                    Note { text: "Green row = estimated switch position from the last reported PWM (not an acknowledgement of the active flight mode). Uses the confirmed channel until changes are saved." }
                    Repeater {
                        model: page.selected==="Flight Modes" ? 6 : 0
                        delegate: Rectangle {
                            id: modeRow
                            required property int index
                            readonly property int slot: index+1
                            readonly property string paramName: "FLTMODE"+slot
                            readonly property var entry: page.modeRows[paramName]
                            readonly property bool live: page.modePosition===slot
                            Layout.fillWidth: true
                            implicitHeight: modeRowLayout.implicitHeight+16
                            radius: 4
                            color: live ? "#243d32" : Theme.panel
                            border.color: live ? "#42bd83" : Theme.light
                            RowLayout {
                                id: modeRowLayout
                                anchors.fill: parent; anchors.margins: 8
                                SetupLabel { text: "Mode "+modeRow.slot; font.bold: modeRow.live; Layout.preferredWidth: 72 }
                                SetupLabel { text: Modes.ranges[modeRow.index]; Layout.preferredWidth: 125 }
                                ModeParamCombo { paramName: modeRow.paramName; Layout.fillWidth: true; Layout.minimumWidth: 125 }
                                SetupLabel { text: modeRow.entry && modeRow.entry.pending ? "Pending" : modeRow.entry && modeRow.entry.writeState==="verified" ? "Verified" : modeRow.entry && modeRow.entry.writeState ? modeRow.entry.writeState : ""; color: modeRow.entry && modeRow.entry.pending ? "#ffd078" : "#80caa3"; Layout.preferredWidth: 80; elide: Text.ElideRight }
                            }
                        }
                    }
                    Note { text: "After saving, move the transmitter switch through every position while disarmed, and verify the mode reported by the controller. No direct mode-change or arm command is sent by this page." }
                }
                ColumnLayout {
                    visible: page.selected==="Battery Monitor" || page.selected==="Battery Monitor 2"
                    Layout.fillWidth: true
                    Layout.maximumWidth: 1050
                    Note { text: "Analog power module configuration and calibration. Compare against an independent meter. Digital monitor settings are displayed but not edited." }
                    RowLayout {
                        SetupButton { text: "Refresh Params"; enabled: backend.canRefreshParameters; onClicked: backend.refreshParameters() }
                        Note { text: backend.parameters.status }
                    }
                    GridLayout {
                        columns: 4; Layout.fillWidth: true
                        Repeater {
                            model: [{label:"Voltage",field:"voltage",unit:" V",digits:2},{label:"Current",field:"current",unit:" A",digits:2},{label:"Remaining",field:"remaining",unit:" %",digits:0},{label:"Consumed",field:"consumed_mah",unit:" mAh",digits:0}]
                            delegate: Rectangle {
                                required property var modelData
                                Layout.fillWidth: true; implicitHeight: 65; radius: 4; color: Theme.alternate; border.color: Theme.mid
                                ColumnLayout {
                                    anchors.fill: parent; anchors.margins: 7
                                    SetupLabel { text: modelData.label; color: "#d0c7bc" }
                                    SetupLabel { text: page.formatLive(page.liveBattery(modelData.field),modelData.digits)+modelData.unit; font.pixelSize: 18; font.bold: true }
                                }
                            }
                        }
                    }
                    Note { text: "Monitor types: 0 Disabled · 3 Analog voltage only · 4 Analog voltage/current. Save monitor type separately, then reboot and refresh."; color: "#efbf75" }
                    GridLayout {
                        columns: 4; Layout.fillWidth: true; rowSpacing: 4
                        SetupLabel { text: "Setting"; font.bold: true }
                        SetupLabel { text: "Vehicle"; font.bold: true }
                        SetupLabel { text: "New value"; font.bold: true }
                        SetupLabel { text: "Action"; font.bold: true }
                        Repeater {
                            model: page.batteryFields
                            delegate: RowLayout {
                                // Each field uses a compact nested row spanning the header columns.
                                required property var modelData
                                readonly property string param: page.batteryPrefix+modelData.key
                                readonly property string current: page.hardwareValue(param)
                                onParamChanged: { if(newBatteryValue) newBatteryValue.text=current==="—"?"":current }
                                onCurrentChanged: { if(newBatteryValue) newBatteryValue.text=current==="—"?"":current }
                                readonly property bool editableField: modelData.key!=="VOLT_PIN" && modelData.key!=="CURR_PIN"
                                readonly property real monitor: Number(page.hardwareValue(page.batteryPrefix+"MONITOR"))
                                readonly property bool supported: modelData.key==="MONITOR" ? (monitor===0||monitor===3||monitor===4) : (monitor===3||monitor===4) && (modelData.key!=="AMP_PERVLT"&&modelData.key!=="AMP_OFFSET"||monitor===4)
                                Layout.columnSpan: 4; Layout.fillWidth: true
                                SetupLabel { text: modelData.label; Layout.preferredWidth: 175 }
                                SetupLabel { text: current; Layout.preferredWidth: 100 }
                                SetupField { id: newBatteryValue; Layout.preferredWidth: 145; text: current==="—"?"":current; enabled: page.hardwareEditable && editableField && supported && current!=="—";  }
                                SetupButton { text: editableField?"Review":"Read only"; enabled: page.hardwareEditable && editableField && supported && current!=="—" && newBatteryValue.text.trim()!=="" && isFinite(Number(newBatteryValue.text)) && Number(newBatteryValue.text)!==Number(current); onClicked: page.reviewHardware(param,newBatteryValue.text) }
                                Item { Layout.fillWidth: true }
                            }
                        }
                    }
                    SetupLabel { text: "Calibrate against independent meter"; font.pixelSize: 17; font.bold: true }
                    Repeater {
                        model: [{label:"Measured voltage (V)",field:"VOLT_MULT",live:"voltage"},{label:"Measured current (A)",field:"AMP_PERVLT",live:"current"}]
                        delegate: RowLayout {
                            required property var modelData
                            readonly property string param: page.batteryPrefix+modelData.field
                            readonly property real reported: page.liveBattery(modelData.live)
                            readonly property real estimate: page.scalePreview(param,meterValue.text,reported)
                            readonly property real monitor: Number(page.hardwareValue(page.batteryPrefix+"MONITOR"))
                            Layout.fillWidth: true
                            SetupLabel { text: modelData.label; Layout.preferredWidth: 175 }
                            SetupField { id: meterValue; placeholderText: "Meter reading"; Layout.preferredWidth: 145 }
                            Connections { target: page; function onSelectedChanged() { meterValue.clear() } }
                            Connections { target: page.backend.parameters; function onChanged() { meterValue.clear() } }
                            SetupLabel { text: "Proposed: "+page.formatLive(estimate,5); Layout.preferredWidth: 155; color: "#ffad76" }
                            SetupButton { text: "Review calibration"; enabled: page.hardwareEditable && (monitor===4||monitor===3&&modelData.live==="voltage") && isFinite(estimate) && estimate>0; onClicked: page.reviewHardware(param,estimate) }
                        }
                    }
                    Note { text: "Keep the load stable while comparing measured and reported values. Current calibration requires a positive measured and reported current. Verify the readings again after writing; never use motors as a calibration load." }
                }
                ColumnLayout {
                    visible: page.selected==="Servo Output"
                    Layout.fillWidth: true
                    Layout.maximumWidth: 1150
                    Note { text: "View servo configuration and live output telemetry. Select a channel and a field to edit one parameter at a time; this page never sends direct PWM output commands." }
                    RowLayout {
                        SetupButton { text: "Refresh Params"; enabled: backend.canRefreshParameters; onClicked: backend.refreshParameters() }
                        Note { text: backend.parameters.status }
                    }
                    SetupLabel { text: "Edit output assignment"; font.bold: true; font.pixelSize: 17 }
                    RowLayout {
                        SetupCombo { id: servoSelect; model: page.servoChannels; Layout.preferredWidth: 85 }
                        SetupCombo { id: servoField; model: ["FUNCTION","REVERSED","MIN","TRIM","MAX"]; Layout.preferredWidth: 140 }
                        SetupLabel { text: "Current: "+page.hardwareValue("SERVO"+page.servoChannels[servoSelect.currentIndex]+"_"+servoField.currentText) }
                        SetupCombo { id: servoFunction; visible: servoField.currentText==="FUNCTION"; model: page.servoFunctions; textRole: "label"; Layout.preferredWidth: 160 }
                        SetupField { id: servoNumber; visible: servoField.currentText!=="FUNCTION"; placeholderText: servoField.currentText==="REVERSED"?"0 / 1":"µs"; Layout.preferredWidth: 120 }
                        SetupButton {
                            text: "Review"; highlighted: true
                            enabled: page.hardwareEditable && page.currentFrameClass>=0 && servoSelect.currentIndex>=0 && (servoField.currentText==="FUNCTION"?servoFunction.currentIndex>=0:servoNumber.text.trim()!==""&&isFinite(Number(servoNumber.text)))
                            onClicked: page.reviewHardware("SERVO"+page.servoChannels[servoSelect.currentIndex]+"_"+servoField.currentText,servoField.currentText==="FUNCTION"?page.servoFunctions[servoFunction.currentIndex].value:servoNumber.text)
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true; implicitHeight: 32; color: Theme.button
                        RowLayout {
                            anchors.fill: parent; anchors.margins: 5
                            SetupLabel { text: "Output"; Layout.preferredWidth: 65; font.bold: true }
                            SetupLabel { text: "Function"; Layout.fillWidth: true; font.bold: true }
                            SetupLabel { text: "Reverse"; Layout.preferredWidth: 65; font.bold: true }
                            SetupLabel { text: "Min"; Layout.preferredWidth: 65; font.bold: true }
                            SetupLabel { text: "Trim"; Layout.preferredWidth: 65; font.bold: true }
                            SetupLabel { text: "Max"; Layout.preferredWidth: 65; font.bold: true }
                            SetupLabel { text: "Live PWM"; Layout.preferredWidth: 75; font.bold: true }
                        }
                    }
                    Repeater {
                        model: page.selected==="Servo Output"?page.servoChannels:[]
                        delegate: Rectangle {
                            required property int modelData
                            readonly property string prefix: "SERVO"+modelData+"_"
                            Layout.fillWidth: true; implicitHeight: 30; color: modelData%2?Theme.alternate:Theme.panel
                            RowLayout {
                                anchors.fill: parent; anchors.margins: 5
                                SetupLabel { text: "SERVO"+modelData; Layout.preferredWidth: 65 }
                                SetupLabel { text: page.functionLabel(page.hardwareValue(prefix+"FUNCTION")); Layout.fillWidth: true }
                                SetupLabel { text: page.hardwareValue(prefix+"REVERSED"); Layout.preferredWidth: 65 }
                                SetupLabel { text: page.hardwareValue(prefix+"MIN"); Layout.preferredWidth: 65 }
                                SetupLabel { text: page.hardwareValue(prefix+"TRIM"); Layout.preferredWidth: 65 }
                                SetupLabel { text: page.hardwareValue(prefix+"MAX"); Layout.preferredWidth: 65 }
                                SetupLabel { text: page.servoPwm(modelData); Layout.preferredWidth: 75; color: "#80caa3" }
                            }
                        }
                    }
                    Note { text: "Min ≤ Trim ≤ Max; Min must be below Max. Motor function numbers are not physical output numbers. Live PWM is shown only for reported port-0 channels; other output mappings are not inferred. Only supported static function choices are editable. Verify all assignments and reboot if required before flight."; color: "#efbf75" }
                }
                ColumnLayout {
                    visible: page.selected==="Motor Test"
                    Layout.fillWidth: true
                    Layout.maximumWidth: 1000
                    Note { text: "REMOVE ALL PROPELLERS. Secure the vehicle and keep a physical power disconnect accessible. Tests are individually confirmed and limited to 1–3 seconds. No all-motor test or automatic repeat."; color: "#ffb4ad" }
                    Note { text: page.currentFrameClass<0?"Read complete frame parameters first.":"Frame: "+page.className(page.currentFrameClass)+" / "+page.typeName(page.currentFrameType)+" · "+page.setup.motorCount+" supported test positions" }
                    RowLayout {
                        SetupButton { text: "Refresh Params"; enabled: backend.canRefreshParameters; onClicked: backend.refreshParameters() }
                        SetupButton { text: "Official motor diagrams"; onClicked: Qt.openUrlExternally("https://ardupilot.org/copter/docs/connect-escs-and-motors.html#motor-order-diagrams") }
                    }
                    RowLayout {
                        Layout.fillWidth: true; spacing: 12
                        Rectangle {
                            Layout.preferredWidth: 260; Layout.preferredHeight: 240; color: Theme.panel; border.color: Theme.mid; radius: 4
                            Canvas {
                                id: motorDiagram; anchors.fill: parent; anchors.margins: 8
                                property var layoutRows: page.motorLayout
                                onLayoutRowsChanged: requestPaint()
                                onWidthChanged: requestPaint()
                                onHeightChanged: requestPaint()
                                onPaint: {
                                    var ctx=getContext("2d"), x=width/2,y=height/2,r=Math.min(width,height)*.32
                                    ctx.clearRect(0,0,width,height); ctx.fillStyle=Theme.foreground; ctx.font="bold 12px sans-serif";ctx.textAlign="center"
                                    if(!layoutRows.length){ctx.fillText("No verified diagram",x,y);return}
                                    ctx.fillText("FRONT ↑",x,12);ctx.lineWidth=3
                                    for(var i=0;i<layoutRows.length;i++){
                                        var a=layoutRows[i], rad=a.angle*Math.PI/180, px=x+r*Math.sin(rad),py=y-r*Math.cos(rad)
                                        ctx.strokeStyle=a.spin==="CW"?"#b0d665":"#65c9f2";ctx.beginPath();ctx.moveTo(x,y);ctx.lineTo(px,py);ctx.stroke();ctx.beginPath();ctx.arc(px,py,15,0,Math.PI*2);ctx.fillStyle=Theme.header;ctx.fill();ctx.stroke();ctx.fillStyle=Theme.foreground;ctx.fillText(String.fromCharCode(64+a.order),px,py+4)
                                    }
                                    ctx.fillStyle=Theme.foreground;ctx.fillRect(x-9,y-9,18,18)
                                }
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            Note { text: "Expected direction: green CW · blue CCW. Test letters are firmware order, not SERVO channel numbers." }
                            RowLayout {
                                SetupLabel { text: "Throttle (%)" }
                                SetupSpin { id: motorSpeed; from: 1; to: 20; value: 5; enabled: !page.setup.busy }
                            }
                            RowLayout {
                                SetupLabel { text: "Duration (s)" }
                                SetupSpin { id: motorDuration; from: 1; to: 3; value: 1; enabled: !page.setup.busy }
                            }
                            SetupButton { text: "Stop test"; highlighted: true; Layout.fillWidth: true; enabled: page.setup.operation==="Motor Test"; onClicked: page.setup.stopMotor() }
                            Note { text: page.setup.status; color: "#ffad76" }
                        }
                    }
                    GridLayout {
                        columns: 2; Layout.fillWidth: true
                        Repeater {
                            model: page.selected==="Motor Test"?page.setup.motorCount:0
                            delegate: SetupButton {
                                required property int index
                                Layout.fillWidth: true; Layout.preferredHeight: 42
                                text: "Test "+String.fromCharCode(65+index)+" — "+page.motorCaption(index+1)
                                enabled: page.hardwareEditable
                                onClicked: {
                                    motorConfirm.motor=index+1;motorConfirm.speed=motorSpeed.value;motorConfirm.duration=motorDuration.value
                                    motorConfirm.frameClass=page.currentFrameClass;motorConfirm.frameType=page.currentFrameType;motorConfirm.open()
                                }
                            }
                        }
                    }
                    Note { text: "A command ACK does not prove motor motion or physical stop. Check rotation directly. Unknown layouts have no inferred direction. Reboot after frame changes before any test." }
                }
                ColumnLayout {
                    visible: page.selected==="USB Joystick"
                    Layout.fillWidth: true
                    Note { text: "Local Linux joystick endpoint / neutral capture. Does not send MAVLink RC overrides or control the aircraft." }
                    RowLayout {
                        SetupButton { text: "Scan"; onClicked: page.joystick.scan() }
                        SetupCombo { id: joystickDevice; model: page.joystick.devices; Layout.fillWidth: true; enabled: !page.joystick.opened }
                        SetupButton { text: page.joystick.opened ? "Close" : "Open"; enabled: page.joystick.opened || joystickDevice.currentIndex>=0; onClicked: { if (page.joystick.opened) page.joystick.closeDevice(); else page.joystick.openDevice(joystickDevice.currentText) } }
                    }
                    Note { text: page.joystick.status }
                    RowLayout {
                        SetupButton { text: "Capture endpoints"; highlighted: true; enabled: page.joystick.opened && !page.joystick.capturing; onClicked: page.joystick.begin() }
                        SetupButton { text: "Capture neutral / finish"; enabled: page.joystick.capturing; onClicked: page.joystick.finish() }
                    }
                    Repeater {
                        model: page.selected==="USB Joystick" ? page.joystick.axes : []
                        delegate: RowLayout {
                            required property var modelData
                            SetupLabel { text: "Axis "+modelData.axis; Layout.preferredWidth: 60 }
                            SetupProgress { from: -32768; to: 32767; value: modelData.value; Layout.fillWidth: true }
                            SetupLabel { text: String(modelData.value); Layout.preferredWidth: 55 }
                            SetupLabel { text: modelData.measured ? modelData.min+" / "+modelData.center+" / "+modelData.max : "Not captured"; Layout.preferredWidth: 195 }
                        }
                    }
                }
            }
        }
    }
}
