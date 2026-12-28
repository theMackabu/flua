local n = tonumber(arg[1]) or 10
local scale = math.tointeger(arg[2]) or 1
local result = 0
for i = 1, n do
    result = result + i * scale
end
print(n, scale, result)
