const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict');
const source=fs.readFileSync(require('node:path').join(__dirname,'../qml/OfflineMap.qml'),'utf8');
const ctx=vm.createContext({zoom:4,maxZoom:19,provider:'street',centerLon:48,centerLat:32,following:true,firstFix:false,viewport:{width:900,height:600},missionRows:[]});
ctx.panel=ctx;
vm.runInContext(`Object.defineProperty(this,'world',{get(){return 256*Math.pow(2,zoom)}})`,ctx);
for(const n of ['tileUrl','px','py','lonAt','latAt','pointVisible','routePoint','screenX','centerOn','fitMission']){
 const start=source.indexOf('    function '+n+'(');assert(start>=0,n);const line=source.slice(start,source.indexOf('\n',start));
 const body=line.endsWith('}')?line:source.slice(start,source.indexOf('\n    }',start)+6);vm.runInContext(body,ctx);
}
assert.equal(ctx.tileUrl(3,4,5),'https://tile.openstreetmap.org/3/4/5.png');ctx.provider='satellite';assert(ctx.tileUrl(3,4,5).endsWith('/tile/3/5/4'));
const wp=(x,y,command=16)=>({x,y,command,frame:3});ctx.missionRows=[wp(29,179.99),wp(29.01,-179.99),wp(0,0,20)];
ctx.fitMission();assert(Math.abs(Math.abs(ctx.centerLon)-180)<0.01);assert(ctx.zoom>10);assert(!ctx.following);assert(ctx.routePoint(wp(29,52)));assert(!ctx.routePoint(wp(29,52,195)));assert(!ctx.pointVisible(wp(0,0,20)));
console.log('Plan map tile ordering, projection, dateline fit and command overlay passed');
