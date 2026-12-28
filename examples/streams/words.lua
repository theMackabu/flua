local counts = {}
local lines = 0
for line in io.lines() do
    lines = lines + 1
    for token in line:gmatch("[%w_]+") do
        local key = token:lower()
        counts[key] = (counts[key] or 0) + 1
    end
end
local query = arg[1] or "lua"
local words, distinct = 0, 0
for word, count in pairs(counts) do
    words = words + count
    distinct = distinct + 1
end
print("lines", lines, "words", words, "distinct", distinct)
print(query, counts[query:lower()] or 0)
