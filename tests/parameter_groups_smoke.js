// Run with Node.js; uses the exact JS loaded by ConfigPage.qml.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');
const G = vm.createContext({});
vm.runInContext(fs.readFileSync(path.join(__dirname, '../qml/ParameterGroups.js'), 'utf8'), G);
const names = rows => Array.from(rows, r => r.name);
const rows = ['CAN_P1_DRIVER','CAN_SLCAN_CPORT','CAN_SLCAN_SDELAY','CAN_SLCAN_SERNUM',
              'CAN_SLCAN_TIMEOUT','ATC_ANG_RLL_P','ATC_RAT_PIT_P','ATC_RAT_RLL_P',
              'SERIAL1_PROTOCOL','SERIAL2_PROTOCOL','FLTMODE1','FLTMODE2',
              'EK3_ENABLE','EK3_SRC1_POSXY','SYSID_THISMAV','TEST','__proto__', '123']
    .sort().map((name,index) => ({name, value:String(index), type:'INT32', index}));
const cat = G.catalog(rows);
assert.equal(G.activeCategory(cat,'CAN'), 'CAN');
assert.equal(G.activeCategory(cat,'missing'), cat.categories[0].key);
assert.deepEqual(names(G.browse(cat,'CAN','CAN_P1')), ['CAN_P1_DRIVER']);
assert.deepEqual(names(G.browse(cat,'CAN','CAN_SLCAN')), ['CAN_SLCAN_CPORT','CAN_SLCAN_SDELAY','CAN_SLCAN_SERNUM','CAN_SLCAN_TIMEOUT']);
assert.equal(G.browse(cat,'CAN','*').length,5);
assert.equal(G.browse(cat,'SERIAL','SERIAL1').length,1);
assert.equal(G.browse(cat,'FLTMODE','').length,2);
assert.equal(G.browse(cat,'EK','EK3_SRC1').length,1);
assert.equal(G.activeSubgroup(cat,'CAN','missing'), '*');
assert.equal(G.activeSubgroup(cat,'CAN','CAN_SLCAN'), 'CAN_SLCAN');
assert.deepEqual(names(G.search(rows,'  serial ')), ['SERIAL1_PROTOCOL','SERIAL2_PROTOCOL']);
assert.equal(G.search(rows,'zzzz').length,0);
assert.equal(G.search(rows,'').length,rows.length);
// Wildcards preserve ordinary substring matching, including partial suffixes.
const wildcardRows = ['EK3_SRC1_POSZ','EK3_SRC2_POSZ','EK3_SRC3_POSZ',
    'EK3_SRC1_POSXY','EK3_SRC2_POSXY','EK3_SRC3_POSXY','EK3_SRC_POSZ','EK3_SRC10_POSZ',
    'EK3_SRC1_VELZ','EK3_SRC1_POSZ_EXTRA','PREFIX_EK3_SRC1_POSZ',
    'EK3_OTHER_POSX','A.B_C','AXB_C','A[B_C','a+b_c'].map(name=>({name}));
const match = query => names(G.search(wildcardRows,query));
assert.deepEqual(match('  ek3_src*_posz  '), ['EK3_SRC1_POSZ','EK3_SRC2_POSZ',
    'EK3_SRC3_POSZ','EK3_SRC_POSZ','EK3_SRC10_POSZ','EK3_SRC1_POSZ_EXTRA','PREFIX_EK3_SRC1_POSZ']);
assert.deepEqual(match('EK3_SRC*_POSX'), ['EK3_SRC1_POSXY','EK3_SRC2_POSXY','EK3_SRC3_POSXY']);
assert.deepEqual(match('  ek3_src*_posx  '), match('EK3_SRC*_POSX'));
assert.deepEqual(match('ek3_*_posx'), ['EK3_SRC1_POSXY','EK3_SRC2_POSXY','EK3_SRC3_POSXY','EK3_OTHER_POSX']);
assert.deepEqual(match('ek3_*_posxy'), match('EK3_SRC*_POSX'));
assert.deepEqual(match('EK3_*_POSX*'), match('ek3_*_posx'));
assert.deepEqual(match('EK3_SRC**_POSZ'), match('EK3_SRC*_POSZ'));
assert.deepEqual(match('*POSZ'), match('EK3_SRC*_POSZ'));
assert.deepEqual(match('SRC*POSX'), match('EK3_SRC*_POSX'));
assert.deepEqual(match('EK3_SRC*'), match('EK3_SRC'));
assert.deepEqual(match('*POSX'), match('POSX'));
assert.deepEqual(match('*'), names(wildcardRows));
assert.deepEqual(match('**'), names(wildcardRows));
assert.deepEqual(match('A.*'), ['A.B_C']);
assert.deepEqual(match('A[*'), ['A[B_C']);
assert.deepEqual(match('a+*'), ['a+b_c']);
assert.deepEqual(match('posxy'), ['EK3_SRC1_POSXY','EK3_SRC2_POSXY','EK3_SRC3_POSXY']);
assert.deepEqual(match('EK3_*_MISSING'), []);

const seen=[];
for(const c of cat.categories) {
    const groups=G.subgroups(cat,c.key);
    assert.equal(groups[0].count,c.count);
    assert.equal(groups.slice(1).reduce((sum,g)=>sum+g.count,0),c.count);
    for(const g of groups.slice(1)) seen.push(...names(G.browse(cat,c.key,g.key)));
}
assert.deepEqual(seen.sort(),names(rows).sort());
// Refresh publishes an empty snapshot first; preferred keys can be reused later.
const empty=G.catalog([]);
assert.equal(G.activeCategory(empty,'CAN'),'');
assert.equal(G.browse(empty,'CAN','*').length,0);
assert.equal(G.subgroups(empty,'CAN').length,0);
const partial=G.catalog(rows.filter(r=>r.name==='CAN_P1_DRIVER'));
assert.equal(G.activeCategory(partial,'CAN'),'CAN');
assert.equal(G.activeSubgroup(partial,'CAN','CAN_SLCAN'),'*');
assert.equal(G.activeSubgroup(cat,'CAN','CAN_SLCAN'),'CAN_SLCAN');
// Large snapshot: every parameter appears exactly once in leaf groups.
const large=Array.from({length:32768},(_,i)=>({name:`P${i%16}_SUB${i%128}_V${i}`,index:i}));
const largeCat=G.catalog(large);
assert.equal(largeCat.categories.reduce((sum,c)=>sum+c.count,0),large.length);
assert.equal(G.browse(largeCat,'P','*').length,large.length);
console.log('Parameter grouping, search, partial snapshot and 32,768-row tests passed.');
