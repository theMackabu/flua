local function wait(kind,x)
    local v=coroutine.yield(kind,x)
    return v
end
local mt={
    __add=function(a,b) return wait("add",b) end,
    __unm=function(a) return wait("neg",a.value) end,
    __index=function(t,k) return wait("read",k) end,
    __newindex=function(t,k,v) rawset(t,k,wait("write",v)+1) end,
    __len=function(t) return wait("len",t.value) end,
    __lt=function(a,b) return wait("less",b.value) end,
    __eq=function(a,b) return wait("equal",a.value) end,
    __concat=function(a,b) return wait("concat",a.value) end,
    __call=function(t,k) local result=wait("call",k); return result,result+1 end,
}
local a=setmetatable({value=3},mt)
local b=setmetatable({value=7},mt)
local task=coroutine.create(function()
    local x=a+5
    local y=-a
    local z=a.missing
    a.extra=99
    local length=#a
    local less=a<b
    local eq=a==b
    local text=a.."!"
    local first,second=a(4)
    return x,y,z,a.extra,length,less,eq,text,first,second
end)
print(coroutine.resume(task))
print(coroutine.resume(task,11,12))
print(coroutine.resume(task,13))
print(coroutine.resume(task,"found"))
print(coroutine.resume(task,4))
print(coroutine.resume(task,89))
print(coroutine.resume(task,true))
print(coroutine.resume(task,false))
print(coroutine.resume(task,"ok"))
print(coroutine.resume(task,7))
print(coroutine.status(task))
