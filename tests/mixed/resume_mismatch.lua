local n=math.tointeger(arg[1]) or 14
local co=coroutine.create(function()
    for i=1,n do coroutine.yield(i) end
end)
local sum=0
for i=1,n do
    local ok,x=coroutine.resume(co)
    sum=sum+x
end
n=3
print(sum,coroutine.resume(co))
print(coroutine.status(co))
print(coroutine.close(co))
local it=coroutine.create(function(last)
    for i=1,last do coroutine.yield(i) end
end)
local k=math.tointeger(arg[1]) or 8
for i=1,k do
    local ok,v=coroutine.resume(it,k)
    sum=sum+v
end
print(sum,coroutine.resume(it,9))
print(coroutine.status(it))
local replies=coroutine.create(function()
    local reply=1
    for i=1,k do
        reply=coroutine.yield(reply+i)
    end
    return reply
end)
for i=1,k do
    local ok,x=coroutine.resume(replies,3*i)
    sum=sum+x
end
print(sum,coroutine.resume(replies,90))
