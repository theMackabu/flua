local function mathcase(x)
    return math.abs(x) + utf8.len("λx")
end
local x = {"a","b","c"}
local y = coroutine.create(function() coroutine.yield(4) end)
print(table.concat(x, "/"), mathcase(-10), ("abc"):upper(), coroutine.resume(y))
print("3" + 4)
