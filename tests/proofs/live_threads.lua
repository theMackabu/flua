collectgarbage("stop")
local weak=setmetatable({},{__mode="v"})
local function check(label)
    collectgarbage()
    print(label,weak.main~=nil,weak.outer~=nil,weak.inner~=nil,weak.temp~=nil)
end

local function receive(value)
    weak.inner=value
    check(1)
    local reply=coroutine.yield(1)
    weak.temp=reply
    check(2)
    value,reply=nil,nil
    check(3)
end
local thread=coroutine.create(function()
    local keep={}
    weak.outer=keep
    receive({})
    check(4)
    print(keep==weak.outer)
end)
local function drive()
    local anchor={}
    weak.main=anchor
    print(coroutine.resume(thread))
    check(5)
    print(coroutine.resume(thread,{}))
    check(6)
end
drive()
check(7)

local function temporary()
    local t={}
    weak.temp=t
    return t
end
local wrap=coroutine.wrap(function(t)
    check("before")
    t=nil
    check("after")
    local second=coroutine.create(function()
        check("inner")
        coroutine.yield()
        check("resumed")
    end)
    local pin={}
    weak.outer=pin
    print(coroutine.resume(second))
    coroutine.yield(temporary())
    check("continued")
    print(coroutine.resume(second))
end)
wrap(temporary())
check("between")
wrap()
check("end")
