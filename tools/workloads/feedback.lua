local function multiply_add(x, y, z, n)
    local total = 0.0
    for i = 1, n do
        total = total + (i*x*y + z)
    end
    return total
end

local n = tonumber(arg[1]) or 2000000
local x = tonumber(arg[2] or "0.125")
local y = tonumber(arg[3] or "2.5")
local z = tonumber(arg[4] or "7.0")
assert(collectgarbage("count") > 0)
print(multiply_add(x, y, z, n))
