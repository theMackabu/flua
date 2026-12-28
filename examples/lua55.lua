global ipairs, print
local function total(...items)
    local sum = 0
    for _, value in ipairs(items) do sum = sum + value end
    return #items, sum
end

local count, sum = total(12, 18, 12)
print("items", count, "total", sum)
