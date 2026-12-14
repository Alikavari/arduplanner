// Match the quoting rules of MavFtp::terminalCommand without executing a command.
var commands = ["cancel","cd","clear","cp","get","help","lcd","lls","lpwd",
                "ls","mkdir","mv","put","pwd","refresh","rm","rmdir","stat"]

function tokenAt(line, cursor) {
    var before = [], start = 0, word = "", quote = "", escape = false, prefix = ""
    for (var i = 0; i <= line.length; ++i) {
        if (i === cursor) prefix = word
        var ch = line.charAt(i)
        if (!ch || (!quote && !escape && /\s/.test(ch))) {
            if (i >= cursor) return {before:before, start:start, end:i, prefix:prefix}
            if (i > start) before.push(word)
            word = ""
            start = i + 1
        } else if (escape) {
            word += ch
            escape = false
        } else if (ch === "\\" && quote !== "'") escape = true
        else if (quote) {
            if (ch === quote) quote = ""
            else word += ch
        } else if (ch === '"' || ch === "'") quote = ch
        else word += ch
    }
}

function encode(name) {
    return /[\s'"\\]/.test(name) ? '"' + name.replace(/["\\]/g, '\\$&') + '"' : name
}

// Only use the two visible directory snapshots. Never request a list on Tab.
function complete(line, cursor, ftp) {
    var token = tokenAt(line, cursor)
    var count = token.before.length
    var cmd = count ? token.before[0].toLowerCase() : ""
    var names = []
    var prefix = token.prefix.toLowerCase()
    if (!count) names = commands
    else {
        var local = cmd === "put" || cmd === "lcd"
        var path = cmd === "cd" || cmd === "lcd" || cmd === "ls"
        var dirs = path || cmd === "rmdir"
        var files = ["put","get","rm","cp"].indexOf(cmd) >= 0
        if (!dirs && !files && cmd !== "stat" && cmd !== "mv") return null
        if (count > 1 && ["put","get","rm","rmdir"].indexOf(cmd) < 0) return null
        var base = ""
        if (path) {
            var current = (local ? ftp.localPath : ftp.remotePath).replace(/\/$/, "") + "/"
            if (token.prefix.indexOf(current) === 0) base = current
            else if (prefix.indexOf("./") === 0) base = "./"
            if (!base && prefix.indexOf(".") === 0) names.push("..")
        }
        var rows = local ? ftp.localRows : ftp.remoteRows
        for (var i = 0; i < rows.length; ++i) {
            var row = rows[i]
            if ((dirs && !row.directory) || (files && row.directory)) continue
            if (!/[\r\n]/.test(row.name)) names.push(base + row.name)
        }
    }
    var matches = names.filter(function(name) { return name.toLowerCase().indexOf(prefix) === 0 })
    if (!matches.length) return null
    return {left:line.slice(0,token.start), right:line.slice(token.end), matches:matches,
            space:!count && token.end === line.length &&
                  ["cd","lcd","get","put","stat","rm","rmdir","mkdir","cp","mv"].indexOf(matches[0]) >= 0}
}

function applyMatch(result, index) {
    var value = result.left + encode(result.matches[index])
    if (result.space && result.matches.length === 1) value += " "
    return {text:value + result.right, cursor:value.length}
}
