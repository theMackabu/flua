local n=math.tointeger(arg[1]) or 8
local co=coroutine.create(function()
    local a,b=0,1
    for i=1,n do
        coroutine.yield(i,a)
        a,b=b,a+b
    end
end)
local s=0
for i=1,n do
    local ok,x,v=coroutine.resume(co)
    assert(ok)
    s=s+v*x
end
print(s,coroutine.status(co))
print(coroutine.resume(co))
print(coroutine.status(co))
