local counts = {}
for line in io.lines() do
    for word in line:gmatch("[%w_]+") do
        local key = word:lower()
        counts[key] = (counts[key] or 0) + 1
    end
end
local n = 0
for _, count in pairs(counts) do n = n + count end
print(n, counts[(arg[1] or "lua"):lower()] or 0)
