const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const api = vm.createContext({});
vm.runInContext(fs.readFileSync(__dirname + "/../qml/TerminalCompletion.js", "utf8"), api);
const ftp = {
    remotePath: "/APM", localPath: "/tmp",
    remoteRows: [{name:"LOGS",directory:true},{name:"Log 1.bin"},{name:"log 2.bin"},{name:'a"b'},{name:"b\\c"}],
    localRows: [{name:"Local folder",directory:true},{name:"Local file"}]
};
function fill(line, index=0, cursor=line.length) {
    const result = api.complete(line,cursor,ftp);
    return result && api.applyMatch(result,index).text;
}
assert.equal(fill("ref"),"refresh");
assert.equal(fill("ge"),"get ");
assert.equal(fill("cd lo"),"cd LOGS");
assert.equal(fill("ls /APM/lo"),"ls /APM/LOGS");
assert.equal(fill("cd ."),"cd ..");
assert.equal(fill("lcd l"),'lcd "Local folder"');
assert.equal(fill("get lo",1),'get "log 2.bin"');
assert.equal(fill('get "Log 1.bin" lo',1),'get "Log 1.bin" "log 2.bin"');
assert.equal(fill('put "loc'),'put "Local file"');
assert.equal(fill('rm Log\\ 1'),'rm "Log 1.bin"');
assert.equal(fill("rmdir log"),"rmdir LOGS");
assert.equal(fill("mv log new",0,6),"mv LOGS new");
assert.equal(fill("cp a"),'cp "a\\"b"');
assert.equal(fill("stat b"),'stat "b\\\\c"');
assert.equal(fill("cp LOGS "),null);
assert.equal(fill("mkdir z"),null);
assert.equal(fill("get local"),null);
assert.equal(fill("put log"),null);
