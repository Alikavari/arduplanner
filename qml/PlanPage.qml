import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Rectangle {
    id: page
    objectName: "planPage"
    required property QtObject mapPreferences
    color: Theme.base
    readonly property var mission: vehicle.mission
    readonly property var rows: mission.rows
    readonly property bool modalOpen: editDialog.visible || confirmDialog.visible || openFile.visible || saveFile.visible
    property int selected: -1
    property string mapMode: "pan"
    property string pendingAction: ""
    property real defaultAltitude: 20
    readonly property var commands: [
        {name:"Waypoint",id:16}, {name:"Loiter unlimited",id:17}, {name:"Loiter turns",id:18},
        {name:"Loiter time",id:19}, {name:"Return to launch",id:20}, {name:"Land",id:21},
        {name:"Takeoff",id:22}, {name:"Spline waypoint",id:82}, {name:"Delay",id:93},
        {name:"Condition yaw",id:115}, {name:"DO_JUMP",id:177}, {name:"Change speed",id:178},
        {name:"Set relay",id:181}, {name:"Set servo",id:183}, {name:"Camera trigger distance",id:206}
    ]
    readonly property var frames: [{name:"Absolute (AMSL)",id:0},{name:"Relative to home",id:3},{name:"Terrain (AGL)",id:10},{name:"Mission / non-position",id:2},{name:"Absolute INT",id:5},{name:"Relative INT",id:6},{name:"Terrain INT",id:11}]
    function nameOf(model,id) { for(var i=0;i<model.length;i++)if(model[i].id===Number(id))return model[i].name;return "Custom #"+id }
    function modelIndex(model,id) { for(var i=0;i<model.length;i++)if(model[i].id===Number(id))return i;return -1 }
    function positionCommand(c) { return [16,17,18,19,21,22,30,31,36,82,84,85,92,94,179,188,189,191,195,201].indexOf(Number(c))>=0 }
    function selectedRow() { return selected>=0 && selected<rows.length ? rows[selected] : null }
    function addAt(lat,lon) {
        if(mission.busy)return
        if(mapMode==="move" && selectedRow()){
            var r=Object.assign({},selectedRow()); r.x=lat;r.y=lon
            if(mission.update(selected,r))mapMode="pan"
        } else if(mapMode==="home" || !rows.length) {
            if(!rows.length){ if(mission.add(16,0,lat,lon,0)){selected=0;mapMode="add";openEdit(0)} }
            else {var home=Object.assign({},rows[0]);home.x=lat;home.y=lon;if(mission.update(0,home)){selected=0;mapMode="pan";openEdit(0)}}
        } else if(mapMode==="add") { if(mission.add(16,3,lat,lon,defaultAltitude))selected=rows.length-1 }
    }
    function useGpsHome() {
        if(!planMap.hasPosition || mission.busy)return
        var d=vehicle.data, altitude=Number(d.altasl)
        if(!isFinite(altitude))return
        if(!rows.length){if(!mission.add(16,0,d.lat,d.lon,altitude))return}
        else {var r=Object.assign({},rows[0]);r.x=d.lat;r.y=d.lon;r.z=altitude;if(!mission.update(0,r))return}
        selected=0;mapMode="pan";planMap.centerOn(d.lat,d.lon);openEdit(0)
    }
    function addCommand() {
        if(!rows.length || mission.busy)return
        // Append a waypoint at the map center, then allow command/frame editing.
        if(mission.add(16,3,planMap.centerLat,planMap.centerLon,defaultAltitude)){selected=rows.length-1;openEdit(selected)}
    }
    function openEdit(i) {
        if(mission.busy||i<0||i>=rows.length)return
        selected=i;editDialog.itemIndex=i;
        var r=rows[i];cmdBox.currentIndex=modelIndex(commands,r.command);commandField.text=String(r.command)
        frameBox.currentIndex=modelIndex(frames,r.frame)
        xField.text=Number(r.x).toFixed(7);yField.text=Number(r.y).toFixed(7);zField.text=String(r.z)
        p1.text=String(r.p1);p2.text=String(r.p2);p3.text=String(r.p3);p4.text=String(r.p4);autoBox.checked=Boolean(r.auto)
        editDialog.errorText="";editDialog.open()
    }
    function confirm(action) { pendingAction=action;confirmDialog.open() }
    function distance(a,b) {
        var rad=Math.PI/180, dlat=(b.x-a.x)*rad,dlon=(b.y-a.y)*rad
        var h=Math.pow(Math.sin(dlat/2),2)+Math.cos(a.x*rad)*Math.cos(b.x*rad)*Math.pow(Math.sin(dlon/2),2)
        return 12742000*Math.asin(Math.sqrt(Math.max(0,Math.min(1,h))))
    }
    readonly property real routeDistance: {
        var prev=null,total=0
        for(var i=0;i<rows.length;i++){var r=rows[i];if(!planMap.routePoint(r)||(i>0&&Number(r.x)===0&&Number(r.y)===0))continue;if(prev)total+=distance(prev,r);prev=r}
        return total
    }
    onRowsChanged: { if(selected>=rows.length)selected=rows.length-1 }
    Connections { target: mission; function onChanged(){if(mission.busy)page.mapMode="pan";else if(mission.status==="Mission downloaded"){page.selected=page.rows.length?0:-1;Qt.callLater(function(){planMap.fitMission()})}} }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 8; spacing: 7
        RowLayout {
            Layout.fillWidth: true; spacing: 6
            Label { text:"MISSION PLAN"; color:Theme.foreground; font.bold:true; font.pixelSize:16 }
            Item { Layout.fillWidth:true }
            Button { text:"New"; enabled:!mission.busy; onClicked:page.confirm("new") }
            Button { text:"Open…"; enabled:!mission.busy; onClicked:mission.dirty?page.confirm("open"):openFile.open() }
            Button { text:"Save as…"; enabled:!mission.busy&&rows.length>0; onClicked:saveFile.open() }
            Button { text:"Read vehicle"; enabled:mission.canRead; onClicked:mission.dirty?page.confirm("read"):mission.download() }
            AppDialogButton { text:"Write mission"; highlighted:true; enabled:mission.canWrite&&rows.length>1; onClicked:page.confirm("write") }
            Button { text:"Clear FC"; enabled:mission.canWrite; onClicked:page.confirm("clear") }
        }
        RowLayout {
            Layout.fillWidth:true
            Label { text:mission.status; color:Theme.foreground; elide:Text.ElideRight; Layout.fillWidth:true; ToolTip.visible:statusHover.hovered; ToolTip.text:text; HoverHandler{id:statusHover} }
            Label { text:mission.dirty?"LOCAL DRAFT":"NO UNUPLOADED EDITS"; color:mission.dirty?"#ffba76":"#9fd8c4"; font.bold:true }
            Label { text:!vehicle.connected?"OFFLINE":vehicle.data.armed?"ARMED — write locked":"CONNECTED"; color:vehicle.data.armed?"#ffb4ad":"#9fd8c4" }
            ProgressBar { visible:mission.busy; value:mission.progress; indeterminate:mission.progress===0; Layout.preferredWidth:100 }
            Button { visible:mission.busy; text:"Cancel transfer"; onClicked:mission.cancel() }
        }
        SplitView {
            id: planSplit
            Layout.fillWidth:true; Layout.fillHeight:true
            orientation:Qt.Horizontal
            ColumnLayout {
                SplitView.fillWidth:true; SplitView.minimumWidth:430; spacing:4
                RowLayout {
                    Layout.fillWidth:true; spacing:4
                    Button { text:"Pan"; checkable:true; checked:page.mapMode==="pan"; onClicked:page.mapMode="pan" }
                    Button { text:"Set home"; enabled:!mission.busy; checkable:true; checked:page.mapMode==="home"; onClicked:page.mapMode="home" }
                    Button { text:"Add WP"; enabled:!mission.busy; checkable:true; checked:page.mapMode==="add"; onClicked:page.mapMode=rows.length?"add":"home" }
                    Button { text:"Move selected"; enabled:!mission.busy&&page.selectedRow()!==null&&planMap.pointVisible(page.selectedRow()); checkable:true; checked:page.mapMode==="move"; onClicked:page.mapMode="move" }
                    Button { text:"Fit route"; enabled:rows.length>0; onClicked:planMap.fitMission() }
                    Item { Layout.fillWidth:true }
                }
                OfflineMap {
                    id:planMap; objectName:"missionMap"
                    Layout.fillWidth:true; Layout.fillHeight:true
                    planning:true; mapPreferences:page.mapPreferences; missionRows:page.rows; selectedItem:page.selected
                    currentItem:mission.dirty?-1:mission.current; addMode:page.mapMode!=="pan"&&!mission.busy
                    onMapClicked:function(lat,lon){page.addAt(lat,lon)}
                    onMarkerClicked:function(index){page.selected=index;missionList.positionViewAtIndex(index,ListView.Contain)}
                }
                Label { Layout.fillWidth:true; color:Theme.muted; wrapMode:Text.WordWrap; text:page.mapMode==="home"?"Click the planned home location; enter its absolute altitude.":page.mapMode==="add"?"Click to add waypoints. Drag to pan, scroll to zoom.":page.mapMode==="move"?"Click a new location for the selected item.":"Pan / zoom the map, or select a mission marker. Route is a preview, not a terrain or flight-path check." }
            }
            Rectangle {
                SplitView.preferredWidth:440; SplitView.minimumWidth:375
                color:Theme.panel; border.color:Theme.light
                ColumnLayout {
                    anchors.fill:parent; anchors.margins:8; spacing:6
                    RowLayout {
                        Layout.fillWidth:true
                        Label { text:"MISSION ITEMS"; font.bold:true; color:Theme.foreground }
                        Item { Layout.fillWidth:true }
                        Label { text:Math.max(0,rows.length-1)+" commands  •  "+(page.routeDistance/1000).toFixed(2)+" km*"; color:"#ffba76" }
                    }
                    RowLayout {
                        Layout.fillWidth:true
                        Button { text:"Home at GPS"; enabled:planMap.hasPosition&&!mission.busy&&vehicle.data.altasl!==undefined; onClicked:page.useGpsHome() }
                        Item { Layout.fillWidth:true }
                        Label { text:"Default WP altitude (m)"; color:Theme.foreground }
                        SpinBox { from:1;to:1000;value:page.defaultAltitude;editable:true;onValueModified:page.defaultAltitude=value }
                    }
                    Rectangle {
                        Layout.fillWidth:true; Layout.fillHeight:true; color:Theme.base; border.color:Theme.light;clip:true
                        ListView {
                            id:missionList; anchors.fill:parent; anchors.margins:2; spacing:2; clip:true
                            model:page.rows; currentIndex:page.selected
                            ScrollBar.vertical:ScrollBar{}
                            delegate: Rectangle {
                                id:row; required property int index; required property var modelData
                                width:ListView.view.width; height:58; radius:3
                                color:page.selected===index?"#5b4030":index%2?Theme.row:"#39332f"
                                border.color:page.selected===index?Theme.accent:Theme.border
                                RowLayout {
                                    anchors.fill:parent;anchors.margins:6;spacing:8
                                    Label { text:row.index===0?"H":String(row.index); color:"#ffba76";font.bold:true;Layout.preferredWidth:28 }
                                    ColumnLayout {
                                        Layout.fillWidth:true; spacing:2
                                        Label { text:row.index===0?"Planned home":page.nameOf(page.commands,row.modelData.command);color:Theme.foreground;font.bold:true;Layout.fillWidth:true;elide:Text.ElideRight }
                                        Label { text:planMap.pointVisible(row.modelData)?Number(row.modelData.x).toFixed(6)+", "+Number(row.modelData.y).toFixed(6):"P1–P4: "+[row.modelData.p1,row.modelData.p2,row.modelData.p3,row.modelData.p4].join(" / ");color:"#c8c2bc";font.pixelSize:11;Layout.fillWidth:true;elide:Text.ElideRight }
                                    }
                                    Label { text:planMap.pointVisible(row.modelData)?Number(row.modelData.z).toFixed(1)+" m\n"+page.nameOf(page.frames,row.modelData.frame):""; color:"#d9d2ca";font.pixelSize:11;horizontalAlignment:Text.AlignRight }
                                }
                                MouseArea { anchors.fill:parent; onClicked:page.selected=row.index; onDoubleClicked:page.openEdit(row.index) }
                            }
                        }
                        Label { anchors.centerIn:parent;visible:!rows.length;width:parent.width-24;wrapMode:Text.WordWrap;horizontalAlignment:Text.AlignHCenter;color:Theme.muted;text:"No mission. Set planned home on the map, read the vehicle, or open a waypoint file." }
                    }
                    RowLayout {
                        Layout.fillWidth:true; spacing:4
                        Button { text:"Add command";enabled:!mission.busy&&rows.length>0;onClicked:page.addCommand() }
                        Button { text:"Edit";enabled:!mission.busy&&page.selected>=0;onClicked:page.openEdit(page.selected) }
                        Button { text:"↑";enabled:!mission.busy&&page.selected>1;onClicked:if(mission.move(page.selected,page.selected-1))page.selected-- }
                        Button { text:"↓";enabled:!mission.busy&&page.selected>0&&page.selected<rows.length-1;onClicked:if(mission.move(page.selected,page.selected+1))page.selected++ }
                        Button { text:"Delete";enabled:!mission.busy&&page.selected>0;onClicked:mission.remove(page.selected) }
                    }
                    Label { Layout.fillWidth:true;wrapMode:Text.WordWrap;color:Theme.muted;font.pixelSize:11;text:"* Straight-line distance between explicit map points. Does not include loiter, RTL, jumps, spline curvature or terrain." }
                }
            }
        }
    }
    FileDialog {
        id:openFile; title:"Open waypoint mission"; fileMode:FileDialog.OpenFile
        nameFilters:["Waypoint files (*.waypoints *.txt *.wpl)","All files (*)"]
        onAccepted: {if(mission.load(selectedFile)){page.selected=0;page.mapMode="pan";Qt.callLater(function(){planMap.fitMission()})}}
    }
    FileDialog {
        id:saveFile; title:"Save QGC WPL 110 mission";fileMode:FileDialog.SaveFile
        nameFilters:["Waypoint files (*.waypoints)","Text files (*.txt)"];defaultSuffix:"waypoints"
        onAccepted:mission.save(selectedFile)
    }
    AppDialog {
        id:confirmDialog
        anchors.centerIn:parent; width:440
        title:page.pendingAction==="write"?"Replace vehicle mission":page.pendingAction==="clear"?"Clear vehicle mission":page.pendingAction==="read"?"Replace local draft":page.pendingAction==="open"?"Open another mission":"New mission"
        primaryText:page.pendingAction==="write"?"Write mission":page.pendingAction==="clear"?"Clear vehicle":"Continue"
        primaryEnabled:!mission.busy && (page.pendingAction==="write"||page.pendingAction==="clear"?mission.canWrite:page.pendingAction==="read"?mission.canRead:true)
        primaryAction:function(){var a=page.pendingAction;confirmDialog.close();if(a==="write")mission.upload();else if(a==="clear")mission.clearVehicle();else if(a==="read")mission.download();else if(a==="open")openFile.open();else {mission.clearDraft();page.mapMode="home";page.selected=-1}}
        Label { width:parent.width;wrapMode:Text.WordWrap;color:Theme.foreground;text:page.pendingAction==="write"?"Replace the flight controller's mission with "+(rows.length-1)+" commands? Review coordinates, altitude frames and parameters first. This does not arm or start the aircraft.":page.pendingAction==="clear"?"Delete all mission commands from the flight controller? The local draft will be retained.":"Replace the current local draft? Unsaved changes may be lost." }
    }
    AppDialog {
        id:editDialog; anchors.centerIn:parent; width:510
        property int itemIndex:-1

        property string errorText:""
        title:itemIndex===0?"Edit planned home":"Edit mission item "+itemIndex
        primaryText:"Apply to draft"; primaryEnabled:!mission.busy
        primaryAction:function(){
            var c=Number(commandField.text), f=frameBox.currentIndex>=0?page.frames[frameBox.currentIndex].id:-1
            var fields=[xField,yField,zField,p1,p2,p3,p4], nums=[]
            for(var i=0;i<fields.length;i++){var t=fields[i].text.trim();var n=Number(t);if(!t||(!isFinite(n)&&!(i>=3&&t.toLowerCase()==="nan"))){errorText="Enter valid numeric values (NaN allowed only for P1–P4).";return}nums.push(n)}
            if(!Number.isInteger(c)||c<1||c>65535){errorText="Invalid MAV_CMD number";return}
            var r={command:c,frame:f,x:nums[0],y:nums[1],z:nums[2],p1:nums[3],p2:nums[4],p3:nums[5],p4:nums[6],auto:autoBox.checked}
            if(mission.update(itemIndex,r))editDialog.close();else errorText=mission.status
        }
        contentItem:ColumnLayout {
            spacing:6
            GridLayout {
                columns:2; Layout.fillWidth:true;columnSpacing:12;rowSpacing:4
                Label{text:"Command";color:Theme.foreground}
                ComboBox{id:cmdBox;model:page.commands;textRole:"name";Layout.fillWidth:true;enabled:editDialog.itemIndex!==0;onActivated:{commandField.text=String(page.commands[index].id);var loc=page.positionCommand(page.commands[index].id);if(!loc){frameBox.currentIndex=3;xField.text="0";yField.text="0";zField.text="0"}else if(frameBox.currentIndex===3){frameBox.currentIndex=1;xField.text=String(planMap.centerLat);yField.text=String(planMap.centerLon);zField.text=String(page.defaultAltitude)} }}
                Label{text:"MAV_CMD ID";color:Theme.foreground}
                AppTextField{id:commandField;Layout.fillWidth:true;readOnly:editDialog.itemIndex===0;onTextEdited:cmdBox.currentIndex=page.modelIndex(page.commands,Number(text))}
                Label{text:"Altitude / frame";color:Theme.foreground}
                ComboBox{id:frameBox;model:page.frames;textRole:"name";Layout.fillWidth:true;enabled:editDialog.itemIndex!==0}
                Label{text:!page.positionCommand(Number(commandField.text))?"Param 5 (integer)":"Latitude";color:Theme.foreground}
                AppTextField{id:xField;Layout.fillWidth:true}
                Label{text:!page.positionCommand(Number(commandField.text))?"Param 6 (integer)":"Longitude";color:Theme.foreground}
                AppTextField{id:yField;Layout.fillWidth:true}
                Label{text:!page.positionCommand(Number(commandField.text))?"Param 7":"Altitude (m)";color:Theme.foreground}
                AppTextField{id:zField;Layout.fillWidth:true}
                Label{text:"Param 1";color:Theme.foreground}
                AppTextField{id:p1;Layout.fillWidth:true}
                Label{text:"Param 2";color:Theme.foreground}
                AppTextField{id:p2;Layout.fillWidth:true}
                Label{text:"Param 3";color:Theme.foreground}
                AppTextField{id:p3;Layout.fillWidth:true}
                Label{text:"Param 4";color:Theme.foreground}
                AppTextField{id:p4;Layout.fillWidth:true}
            }
            CheckBox{id:autoBox;text:"Auto-continue";enabled:editDialog.itemIndex!==0}
            Label { Layout.fillWidth:true;wrapMode:Text.WordWrap;color:Theme.muted;font.pixelSize:11;text:editDialog.itemIndex===0?"Planned home is a reference. It does not set the actual home of the aircraft.":"Parameters depend on the MAV_CMD and vehicle firmware. Verify the command semantics before uploading." }
            Label { Layout.fillWidth:true;visible:editDialog.errorText.length>0;text:editDialog.errorText;color:"#ffb4ad";wrapMode:Text.WordWrap }
        }
    }
}
