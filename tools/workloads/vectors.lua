local Vector = {}
Vector.__index = Vector

local function vector(x, y)
    return setmetatable({x = x, y = y}, Vector)
end

function Vector.__add(a, b)
    return vector(a.x + b.x, a.y + b.y)
end

function Vector:dot(other)
    return self.x * other.x + self.y * other.y
end

local base = vector(3, -4)
local total = 0
for i = 1, tonumber(arg[1]) or 160000 do
    local extra = vector(i % 11, i % 7)
    local v = base + extra
    total = total + v:dot(extra)
end
print(total)
