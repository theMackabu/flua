local trace=""
local function guard(label)
    return setmetatable({}, {__close=function(_,reason)
        trace=trace..label..":"..tostring(reason)..","
    end})
end
local function inner()
    local resource <close> = guard("child")
    local answer=coroutine.yield("child")
    if answer==0 then error("empty",0) end
    return answer,answer*2
end
local function outer()
    local resource <close> = guard("parent")
    local a,b=inner()
    return a+b,a,b
end
local function handler(msg)
    trace=trace.."handler,"
    return "caught "..msg
end
local function run()
    local ok,a,b,c=xpcall(outer,handler)
    return ok,a,b,c
end
local co=coroutine.create(run)
print(coroutine.resume(co))
print(coroutine.resume(co,0))
print(trace)
trace=""
co=coroutine.create(run)
print(coroutine.resume(co))
print(coroutine.resume(co,10))
print(trace)
trace=""
co=coroutine.create(outer)
print(coroutine.resume(co))
print(coroutine.resume(co,0))
print(coroutine.status(co),trace)
print(coroutine.close(co))
print(trace)
co=coroutine.create(function()
    return pcall(coroutine.yield,1,2,3)
end)
print(coroutine.resume(co))
print(coroutine.resume(co,8,nil,42))

local function boom() error("text") end
local function fail() assert(false,"failure") end
print(pcall(boom))
print(pcall(fail))
print(pcall(error,42))

local function missing()
    local resource <close> = guard("missing")
    error()
end
trace=""
print(pcall(missing))
print(pcall(error,nil))
print(pcall(assert,false,nil))
print(pcall(error,false))
print(pcall(error,arg[1],0))
print(xpcall(error,function(e) return type(e) end,arg[1],0))
print(xpcall(missing,function(e) return type(e) end))
print(xpcall(missing,function(e) return e end))
print(xpcall(missing,function() end))
print(xpcall(missing,function() return false end))
print(trace)
trace=""
co=coroutine.create(function() coroutine.yield(1); missing() end)
print(coroutine.resume(co))
print(coroutine.resume(co))
print(coroutine.close(co))
print(trace)
