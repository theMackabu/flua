local Vec = {}
local function vec(x, y)
    return setmetatable({x=x, y=y}, Vec)
end
function Vec.__add(p, q)
    return vec(p.x + q.x, p.y + q.y)
end

local original = vec(9, -11)
local position = original
local n = tonumber(arg[1]) or 250000
for i=1,n do
    position = position + vec(i % 23, i % 71)
end
print(position.x, position.y, original.x, original.y)
