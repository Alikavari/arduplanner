// Run with node tests/gesture_logic_smoke.js. Exercises actual QML JS functions,
// not Qt pointer delivery (covered manually in the GUI).
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const path = require('node:path');
const read = file => fs.readFileSync(path.join(__dirname, '..', file), 'utf8');
function extract(source, name) {
    const start = source.indexOf('    function ' + name + '(');
    assert(start >= 0, name);
    const end = source.indexOf('\n    }', start);
    assert(end >= 0, name);
    return source.slice(start, end + 6);
}
const main = read('qml/Main.qml');
let copied = '', restarted = 0;
const ui = vm.createContext({page:'DATA', hudFocused:false, gestureNotice:'',
    desktopActions:{copyText(text){copied=text;return true;}},
    gestureNoticeTimer:{restart(){restarted++;}}});
vm.runInContext(extract(main,'toggleHudFocus')+'\n'+extract(main,'copyQuickValue'),ui);
ui.toggleHudFocus(); assert.equal(ui.hudFocused,true);
ui.toggleHudFocus(); assert.equal(ui.hudFocused,false);
ui.page='CONFIG';ui.toggleHudFocus();assert.equal(ui.hudFocused,false);
ui.copyQuickValue('Altitude','1.2 m');assert.equal(copied,'Altitude: 1.2 m');
ui.copyQuickValue('GPS','— / —');assert.equal(copied,'Altitude: 1.2 m');
assert.equal(ui.gestureNotice,'No complete value available to copy');
ui.desktopActions.copyText=()=>false;ui.copyQuickValue('Altitude','2 m');assert.equal(ui.gestureNotice,'Clipboard unavailable');
assert.equal(restarted,3);
const map = read('qml/OfflineMap.qml');
const ctx = vm.createContext({zoom:4,maxZoom:19,following:true,firstFix:false,centerLon:48,centerLat:32});
vm.runInContext(`Object.defineProperty(this,'world',{get(){return 256*Math.pow(2,zoom)}})`,ctx);
// Existing map projection functions are single-line declarations.
for (const n of ['px','py','lonAt','latAt']) {
    const line=map.split('\n').find(l=>l.trim().startsWith('function '+n+'('));
    assert(line,n);vm.runInContext(line,ctx);
}
vm.runInContext(extract(map,'zoomAt')+'\n'+extract(map,'gestureZoom'),ctx);
const x=120,y=-65;
const coordinate=()=>[ctx.lonAt(ctx.px(ctx.centerLon)+x),ctx.latAt(ctx.py(ctx.centerLat)+y)];
const original=coordinate();
ctx.gestureZoom(1,x,y);assert.equal(ctx.zoom,5);assert.equal(ctx.following,false);assert.equal(ctx.firstFix,true);
coordinate().forEach((v,i)=>assert(Math.abs(v-original[i])<1e-8));
ctx.gestureZoom(-1,x,y);assert.equal(ctx.zoom,4);coordinate().forEach((v,i)=>assert(Math.abs(v-original[i])<1e-8));
ctx.zoom=19;ctx.following=true;ctx.gestureZoom(1,x,y);assert.equal(ctx.following,true);assert.equal(ctx.zoom,19);
ctx.zoom=2;ctx.following=true;ctx.gestureZoom(-1,x,y);assert.equal(ctx.following,true);assert.equal(ctx.zoom,2);
console.log('Gesture logic checks passed');
