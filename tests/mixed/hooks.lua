local function loop(t)
    local a=0
    for _,v in ipairs(t) do
        a=a+v
    end
    return a
end

local log={}
local function hook(event,line)
    local info=debug.getinfo(2,"f")
    if info.func==loop then
        log[#log+1]=event .. (line or "")
    end
end
debug.sethook(hook, "crl",1)
local result = loop({1,2,3})
debug.sethook()
print(result,table.concat(log, " "))

local function iterator(_, i)
    local x = coroutine.yield(i)
    if x then return i+1,x end
end
local function runner()
    local sum=0
    for k,v in iterator,nil,0 do
        sum=sum+k*v
    end
    return sum
end
local thread=coroutine.create(runner)
print(coroutine.resume(thread))
print(coroutine.resume(thread,6))
print(coroutine.resume(thread,11))
print(coroutine.resume(thread,false))

local function record(...)
    local first, last = ...
    return {a=first, b=2, c=3, d=4, e=5, f=6, g=7, h=last}
end
local trace = {}
debug.sethook(function(event, line)
    if debug.getinfo(2, "f").func == record then
        trace[#trace+1] = event .. (line or "")
    end
end, "crl", 1)
local row = record("left", "right")
debug.sethook()
row.i = 9
collectgarbage("collect")
print(row.a, row.h, row.b + row.g + row.i, table.concat(trace, " "))
