local count = math.tointeger(arg[1]) or 20
local fibonacci = coroutine.wrap(function()
    local a, b = 0, 1
    for i = 1, count do
        coroutine.yield(i, a)
        a, b = b, a + b
    end
end)

local checksum = 0
for i, value in fibonacci do
    checksum = checksum + i * value
end
print(checksum)
