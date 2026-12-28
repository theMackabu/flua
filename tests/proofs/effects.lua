print(collectgarbage("isrunning"),collectgarbage("generational"))
print(collectgarbage("stop"),collectgarbage(),collectgarbage("isrunning"))
print(collectgarbage("incremental"),collectgarbage("restart"),collectgarbage("isrunning"))
print(collectgarbage("generational"))
local value=0
local function step(delta)
    value=value+delta
    return value,delta
end
local function fail(x)
    value=value+x
    error("broken",0)
end
print(pcall(step,10))
print(pcall(fail,5))
print(value)
local function handler(error)
    value=value+10
    return "["..error.."]"
end
print(xpcall(fail,handler,2))
print(value)
print(pcall(pcall,fail,1))
print(value)
local obj={}
local ok,msg=pcall(error,obj,0)
print(ok,rawequal(msg,obj))
local co=coroutine.create(function()
    coroutine.yield(value)
    error("from task",0)
end)
print(coroutine.resume(co))
print(coroutine.resume(co))
print(coroutine.status(co))
print(coroutine.close(co))
print(coroutine.close(co))
