global print, setmetatable, ipairs, collectgarbage, coroutine, pcall, error, string
local function counter(initial)
    return function(delta)
        initial = initial + delta
        return initial
    end
end

local function tally(...items)
    local sum = 0
    for i, item in ipairs(items) do sum = sum + item end
    return sum, #items
end

local mt = {__add = function(a,b) return a.value + b.value end}
local a = setmetatable({value=10}, mt)
local b = setmetatable({value=32}, mt)
local next_value = counter(a+b)
collectgarbage("collect")
print(next_value(1),next_value(2),tally(4,8,16))

local co = coroutine.create(function(x)
    local y = coroutine.yield(x * 2)
    return y + 1
end)
print(coroutine.resume(co, 21))
print(coroutine.resume(co, 9))

local ok, message = pcall(function() error("caught",0) end)
print(ok,message)
do
    local guard <close> = setmetatable({}, {__close=function() print("closed") end})
    print(string.format("bits: %d", (12 << 1) | 3))
end
