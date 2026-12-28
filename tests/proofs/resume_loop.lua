local n=math.tointeger(arg[1]) or 85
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
print(coroutine.status(co),coroutine.resume(co))

local nextval=coroutine.wrap(function()
    local total=0.5
    for i=n,-3,-3 do
        total=total+0.5*i
        coroutine.yield(total,i)
    end
end)
local y,z=0.0,0
for i=n,-3,-3 do
    local a,b=nextval()
    y=y+a
    z=z+b
end
print(y,z,select('#',nextval()))
local step=coroutine.resume
local f=coroutine.create(function(k)
    for i=1,k do coroutine.yield(i,-i) end
end)
for i=1,n do
    local ok,a,b=step(f,n)
    s=s+a*b
end
print(s,coroutine.status(f),coroutine.close(f))
print(coroutine.status(f))
