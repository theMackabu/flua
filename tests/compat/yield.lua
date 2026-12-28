local function twice(x) return x*2 end
local function pause(a)
    local n=coroutine.yield("native",a)
    return twice(n)
end
local f=assert(load([[
    local fn, x=...
    local r=fn(x)
    local y=coroutine.yield("loaded",r)
    return fn(y)+r
]],"=generated"))
local thread=coroutine.create(function() return f(pause,12) end)
print(coroutine.resume(thread))
print(debug.getinfo(thread,2,"S").source)
collectgarbage("collect")
print(coroutine.resume(thread,10))
print(coroutine.resume(thread,44))
print(coroutine.resume(thread,5))
print(coroutine.status(thread))

local mt=assert(load([[return {__index=function(t,k)
    return coroutine.yield("index",k)
end}]]))()
local function read(t) return t.n+1 end
local co=coroutine.create(read)
print(coroutine.resume(co,setmetatable({},mt)))
print(coroutine.resume(co,31))
