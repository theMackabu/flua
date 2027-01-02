local function record(t)
    return table.concat(t, ",")
end

local data = {9, 2, 3, 1, 5, 8, 7, 4, 6}
local reads, writes, calls = 0, 0, 0
local proxy = setmetatable({}, {
    __len = function() return #data end,
    __index = function(_, k) reads = reads + 1; return data[k] end,
    __newindex = function(_, k, v) writes = writes + 1; data[k] = v end,
})
table.sort(proxy, function(x, y)
    calls = calls + 1
    return x > y
end)
print(record(data), reads, writes, calls)

local changed = false
local mixed = {4, 3.5, 0, 1, -2, 4.5, 2, math.maxinteger, 2.0^63}
table.sort(mixed, function(x, y)
    if not changed then
        changed = true
        for k = 20, 200 do mixed[k] = k end
        collectgarbage("collect")
    end
    return x < y
end)
print(table.concat(mixed, ",", 1, 9), mixed[200])

local meta = {__lt = function(a,b) collectgarbage("step"); return a.k < b.k end}
local rows = {}
for i = 1, 65 do rows[i] = setmetatable({k = 66 - i}, meta) end
table.sort(rows)
for i, row in ipairs(rows) do assert(row.k == i) end
print(#rows)

local ok, reason = pcall(table.sort, data, function() error("comparison", 0) end)
print(ok, reason)
table.sort(data)
print(record(data))
