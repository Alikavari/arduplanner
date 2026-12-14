const assert=require('assert'), fs=require('fs'), vm=require('vm');
const ctx=vm.createContext({});
vm.runInContext(fs.readFileSync('qml/FlightModes.js','utf8'),ctx);
for(const [pwm,slot] of [[0,0],[900,0],[901,1],[1230,1],[1231,2],[1360,2],[1361,3],[1490,3],[1491,4],[1620,4],[1621,5],[1749,5],[1750,6],[2199,6],[2200,0],[65535,0],[NaN,0],[undefined,0]])assert.equal(ctx.position(pwm),slot);
assert(ctx.allowed('FLTMODE1',16));assert(ctx.allowed('FLTMODE6',28));assert(!ctx.allowed('FLTMODE7',16));assert(!ctx.allowed('FLTMODE1',8));assert(!ctx.allowed('FLTMODE1',999));assert(ctx.allowed('FLTMODE_CH',0));assert(ctx.allowed('FLTMODE_CH',15));assert(!ctx.allowed('FLTMODE_CH',4));assert(!ctx.allowed('FLTMODE_CH',16));assert.equal(ctx.label('FLTMODE1',16),'PosHold');assert.equal(ctx.label('FLTMODE1',999),'Unknown (999)');assert.equal(new Set(ctx.modes.map(x=>x.code)).size,ctx.modes.length);
console.log('Flight modes: PWM boundaries, mode and channel validation passed');
