// Pure helpers used by the Status view and its smoke test.
function filter(keys, query, source) {
    var q = String(query).trim().toLowerCase()
    var matcher = null
    if (q.indexOf('*') >= 0) {
        var pattern = q.split(/\*+/).map(function(p) {
            return p.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')
        }).join('.*')
        matcher = new RegExp('^' + pattern + '$', 'i')
    }
    return keys.filter(function(key) {
        var raw = key.indexOf('.') >= 0
        if ((source === 1 && raw) || (source === 2 && !raw)) return false
        return !q || (matcher ? matcher.test(key) : key.toLowerCase().indexOf(q) >= 0)
    }).sort()
}
