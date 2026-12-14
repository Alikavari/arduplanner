const fs=require('fs'),vm=require('vm'),assert=require('assert');
const qml=fs.readFileSync(__dirname+'/../qml/SetupPage.qml','utf8');
const start=qml.indexOf('    function compassDeviceType('),end=qml.indexOf('    readonly property var compassInfo:',start);
const ctx=vm.createContext({});vm.runInContext(qml.slice(start,end),ctx);
const a=(10<<16)|(0x0e<<8)|(2<<3)|1,b=(17<<16)|(0x22<<8)|3,c=(8<<16)|(0x1e<<8)|2;
const rows=Object.entries({COMPASS_PRIO1_ID:b,COMPASS_PRIO2_ID:a,COMPASS_DEV_ID:a,COMPASS3_DEV_ID:c,COMPASS_EXTERNAL:1,COMPASS_ORIENT:4,COMPASS_USE:1,COMPASS3_EXTERN:0,COMPASS3_ORIENT:0,COMPASS3_USE:0}).map(([name,value])=>({name,value}));
const result=ctx.compassRows(rows,true);
assert.equal(result.length,3);assert.equal(result[0].cells[0],'1');assert.equal(result[0].missing,true);assert.equal(result[0].cells[4],'RM3100');assert.equal(result[1].cells[2],'I2C / 2');assert.equal(result[1].cells[3],'0xE');assert.equal(result[1].cells[4],'IST8310');assert.equal(result[1].cells[6],'Yes');assert.equal(result[2].cells[0],'—');assert.equal(result[2].cells[6],'No');assert.equal(result[2].cells[8],'No');assert.equal(ctx.compassRows(rows,false)[0].cells[5],'Unknown');assert.equal(ctx.compassRows([],true).length,0);
console.log('Compass device grouping, decoding, missing and partial snapshots passed');
