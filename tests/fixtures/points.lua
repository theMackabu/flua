local function distance2(x, y)
    local point = {x=x, y=y}
    local alias = point
    alias.y = alias.y + 1
    return point.x * point.x + point.y * point.y
end

local values = {distance2(3, 3), distance2(5, 11), 6}
local total = 0
for i = 1, #values do
    total = total + values[i]
end
print(total)
