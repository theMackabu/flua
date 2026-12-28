local function work(n)
    local x=n*2
    local function get() return x end
    coroutine.yield(get)
    return get(),x
end
local co=coroutine.create(function() local v,q=work(20);return v,q end)
local ok,get=coroutine.resume(co)
print(ok,get())
for i=0,3 do
    local info=debug.getinfo(co,i)
    if info then print(i,info.what,info.currentline,info.name,info.namewhat,info.istailcall) else print(i) end
end
print(debug.getlocal(co,1,2))
print(debug.setlocal(co,1,2,51))
print(get())
print(coroutine.resume(co))

local function leaf()
    local j=coroutine.yield("ready")
    coroutine.yield(j*2)
    return 3
end
local function layer(x,...)
    local function read() return x end
    coroutine.yield(read)
    local v=leaf()
    return v,read(),x
end
local inner=coroutine.create(layer)
local ok,read=coroutine.resume(inner,14,40,50)
print(ok,read(),debug.getlocal(inner,1,-2))
print(coroutine.resume(inner))
print(debug.getinfo(inner,2,"nf").func==layer)
print(debug.setlocal(inner,2,1,21),read())
print(coroutine.resume(inner,11))
print(debug.getlocal(inner,2,1))
debug.setupvalue(read,1,29)
print(debug.getlocal(inner,2,1))
print(coroutine.resume(inner))
print(read(),coroutine.status(inner))
