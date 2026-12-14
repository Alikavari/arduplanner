// ArduCopter 4.6.3 Parameters.cpp: FLTMODE1..6, FLTMODE_CH.
// This is a configuration catalog, not proof that a mode is available on a given build.
var modes = [
    {code:0,label:"Stabilize"},{code:1,label:"Acro"},{code:2,label:"AltHold"},
    {code:3,label:"Auto"},{code:4,label:"Guided"},{code:5,label:"Loiter"},
    {code:6,label:"RTL"},{code:7,label:"Circle"},{code:9,label:"Land"},
    {code:11,label:"Drift"},{code:13,label:"Sport"},{code:14,label:"Flip"},
    {code:15,label:"AutoTune"},{code:16,label:"PosHold"},{code:17,label:"Brake"},
    {code:18,label:"Throw"},{code:19,label:"Avoid ADSB"},{code:20,label:"Guided NoGPS"},
    {code:21,label:"Smart RTL"},{code:22,label:"FlowHold"},{code:23,label:"Follow"},
    {code:24,label:"ZigZag"},{code:25,label:"SystemID"},{code:26,label:"Heli Autorotate"},
    {code:27,label:"Auto RTL"},{code:28,label:"Turtle"}
]
var channels = [{code:0,label:"Disabled"}]
for (var c=5; c<=15; ++c) channels.push({code:c,label:"Channel "+c})
var ranges = ["≤ 1230 µs","1231–1360 µs","1361–1490 µs","1491–1620 µs","1621–1749 µs","≥ 1750 µs"]
function isModeParam(name) { return name==="FLTMODE_CH" || /^FLTMODE[1-6]$/.test(name) }
function indexOfCode(options, code) {
    for (var i=0;i<options.length;++i) if (options[i].code===code) return i
    return -1
}
function allowed(name, code) { return isModeParam(name) && indexOfCode(name==="FLTMODE_CH"?channels:modes,code)>=0 }
function label(name,code) {
    var options=name==="FLTMODE_CH"?channels:modes, i=indexOfCode(options,code)
    return i<0?"Unknown ("+code+")":options[i].label
}
function position(pwm) {
    // Suppress invalid/unavailable samples; this is an estimate, not the firmware's debounced state.
    if (!Number.isFinite(pwm) || pwm<=900 || pwm>=2200) return 0
    return pwm<=1230?1:pwm<=1360?2:pwm<=1490?3:pwm<=1620?4:pwm<=1749?5:6
}
