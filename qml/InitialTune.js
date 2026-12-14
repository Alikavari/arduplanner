// Independent preview of Mission Planner ConfigInitialParams calculations.
// No parameter write API. Limit to conventional Copter inputs.
function calculate(prop, cells, vmax, vmin, snapshot, tmotor, optional) {
    if (![prop,cells,vmax,vmin].every(isFinite) || prop<2 || prop>40 || cells<1 || cells>24 || cells%1 || vmin<2 || vmax>4.5 || vmax-vmin<0.4) return []
    var old = {}; for (var i=0;i<snapshot.length;i++) old[snapshot[i].name]=snapshot[i].value
    var round100 = function(x){return Math.round(x/100)*100}
    var yaw = Math.max(8000,round100(36000-900*prop))
    var pr = Math.max(10000,round100(235771-15083.7121*prop+343.39216*prop*prop-2.613267*prop*prop*prop))
    var gyro=Math.max(20,Math.round(289.22*Math.pow(prop,-0.838)))
    var f=Math.max(10,gyro/2)
    var p={ACRO_YAW_P:yaw/9000,INS_GYRO_FILTER:gyro,INS_ACCEL_FILTER:10,ATC_THR_MIX_MAN:0.1,MOT_THST_EXPO:Math.min(0.8,Math.round((0.15686*Math.log(prop)+0.23693)*100)/100),MOT_THST_HOVER:0.2,BATT_ARM_VOLT:(cells-1)*0.1+(vmin+0.3)*cells,BATT_CRT_VOLT:(vmin+0.2)*cells,BATT_LOW_VOLT:(vmin+0.3)*cells,MOT_BAT_VOLT_MAX:vmax*cells,MOT_BAT_VOLT_MIN:vmin*cells}
    if (old.ATC_ACC_P_MAX!==undefined && old.ATC_ACCEL_P_MAX===undefined) {p.ATC_ACC_P_MAX=pr/100;p.ATC_ACC_R_MAX=pr/100;p.ATC_ACC_Y_MAX=yaw/100}
    else {p.ATC_ACCEL_P_MAX=pr;p.ATC_ACCEL_R_MAX=pr;p.ATC_ACCEL_Y_MAX=yaw}
    for (var j=0;j<3;j++){var axis=['PIT','RLL','YAW'][j],prefix='ATC_RAT_'+axis+'_';if(old[prefix+'FILT']!==undefined && old[prefix+'FLTD']===undefined)p[prefix+'FILT']=j===2?2:f;else {p[prefix+'FLTD']=j===2?0:f;p[prefix+'FLTE']=j===2?2:0;p[prefix+'FLTT']=f}}
    if (tmotor) { p.MOT_THST_EXPO=0.2; p.MOT_PWM_MIN=1100; p.MOT_PWM_MAX=1940 }
    if (optional) { p.BATT_FS_CRT_ACT=1; p.BATT_FS_LOW_ACT=2; p.FENCE_ACTION=3; p.FENCE_ALT_MAX=120; p.FENCE_ENABLE=1; p.FENCE_RADIUS=150; p.FENCE_TYPE=7 }
    return Object.keys(p).sort().map(function(k){return {name:k,current:old[k]===undefined?'Not in snapshot':old[k],proposed:Number(p[k].toFixed(4))}})
}
