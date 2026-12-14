const fs=require('fs'),vm=require('vm'),assert=require('assert');
const ctx=vm.createContext({});vm.runInContext(fs.readFileSync(__dirname+'/../qml/InitialTune.js','utf8'),ctx);
const rows=ctx.calculate(9,4,4.2,3.3,[]);const m=Object.fromEntries(rows.map(x=>[x.name,x.proposed]));
assert.equal(m.MOT_BAT_VOLT_MAX,16.8);assert.equal(m.MOT_BAT_VOLT_MIN,13.2);assert.equal(m.BATT_LOW_VOLT,14.4);assert.equal(ctx.calculate(0,4,4.2,3.3,[]).length,0);assert.equal(ctx.calculate(9,4,3.3,4.2,[]).length,0);
assert(ctx.calculate(9,4,4.2,3.3,[{name:'ATC_ACC_P_MAX',value:'100'}]).some(x=>x.name==='ATC_ACC_P_MAX'));console.log('Initial tune preview tests passed');

const preset=Object.fromEntries(ctx.calculate(9,4,4.2,3.3,[],true,true).map(x=>[x.name,x.proposed]));
assert.equal(preset.MOT_THST_EXPO,0.2);assert.equal(preset.MOT_PWM_MIN,1100);assert.equal(preset.FENCE_ENABLE,1);
assert.equal(ctx.calculate(9,24,4.2,3.3,[]).length>0,true);
