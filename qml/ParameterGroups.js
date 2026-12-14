// Name-based navigation over the PARAM_VALUE snapshot.
// This is not firmware metadata (Standard/Advanced, units or descriptions).
function catalog(rows) {
    var byCategory = Object.create(null)
    for (var i = 0; i < rows.length; ++i) {
        var row = rows[i]
        var parts = String(row.name).split("_")
        var prefix = parts[0]
        var category = prefix.replace(/[0-9]+$/, "") || "Other"
        var subgroup = parts.length > 2 && parts[1] ? prefix + "_" + parts[1]
                      : parts.length > 1 && prefix !== category && prefix ? prefix : ""
        if (!byCategory[category])
            byCategory[category] = { key: category, rows: [], groups: Object.create(null) }
        var entry = byCategory[category]
        entry.rows.push(row)
        if (!entry.groups[subgroup]) entry.groups[subgroup] = []
        entry.groups[subgroup].push(row)
    }
    var keys = Object.keys(byCategory).sort()
    var categories = []
    for (var j = 0; j < keys.length; ++j) {
        var item = byCategory[keys[j]]
        categories.push({ key: item.key, label: item.key, count: item.rows.length })
    }
    return { categories: categories, byCategory: byCategory }
}

function activeCategory(data, preferred) {
    if (data.byCategory[preferred]) return preferred
    return data.categories.length ? data.categories[0].key : ""
}

function subgroups(data, category) {
    var entry = data.byCategory[category]
    if (!entry) return []
    var result = [{ key: "*", label: "All", count: entry.rows.length }]
    var keys = Object.keys(entry.groups).sort()
    for (var i = 0; i < keys.length; ++i) {
        var key = keys[i]
        result.push({ key: key, label: key || "General", count: entry.groups[key].length })
    }
    return result
}

function activeSubgroup(data, category, preferred) {
    var entry = data.byCategory[category]
    return entry && entry.groups[preferred] ? preferred : "*"
}

function browse(data, category, subgroup) {
    var entry = data.byCategory[category]
    if (!entry) return []
    return subgroup === "*" ? entry.rows : (entry.groups[subgroup] || [])
}

function search(rows, query) {
    var q = String(query).trim().toUpperCase()
    if (!q) return rows
    // Plain queries retain case-insensitive substring matching. A query with
    // '*' is a whole-name glob: each star matches zero or more characters.
    if (q.indexOf("*") === -1)
        return rows.filter(function(row) { return String(row.name).toUpperCase().indexOf(q) !== -1 })
    var parts = q.split(/\*+/)
    // Escape regex metacharacters in each literal segment; only '*' is special.
    var pattern = parts.map(function(part) {
        return part.replace(/[.*+?^${}()|[\]\\]/g, "\\$&")
    }).join(".*")
    var matcher = new RegExp("^" + pattern + "$", "i")
    return rows.filter(function(row) { return matcher.test(String(row.name)) })
}
