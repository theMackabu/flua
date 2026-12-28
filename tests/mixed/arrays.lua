local function dot(x,y,n)
    local s=0
    for i=1,n do s=s+x[i]*y[i] end
    return s
end
local function sum(x,n)
    local s=0.0
    for i=n,1,-1 do s=s+x[i] end
    return s
end
local x,y={},{}
for i=1,5000 do x[i]=i; y[i]=i%7 end
print(dot(x,y,#x),sum(y,#y))
print(dot(x,x,50),dot(x,x,0))
y[4980]=0.5
print(dot(x,y,#x),sum(y,#y))
local z={0.25,-0.125,3.50}
print(sum(z,3),dot(z,z,3))
local hits=0
local mt={__index=function(t,k)
    hits=hits+1
    return k+7
end}
y[4980]=nil
setmetatable(y,mt)
print(dot(x,y,#x),hits)
print(dot(x,y,5001-1),hits)
local sentinel=setmetatable({1,2},mt)
print(dot(sentinel,sentinel,4),hits)
sentinel[2]=false
print((pcall(dot,sentinel,x,3)),hits)
local obj=setmetatable({}, {__mul=function(a,b) return coroutine.yield("mul",a) end})
local a={1,5,obj}
local co=coroutine.create(function() return dot(x,a,3) end)
print(coroutine.resume(co))
collectgarbage("collect")
print(coroutine.resume(co,9))

local function take(list,i) return list[i] end
local function scan(t)
    local n=0
    for i=1,#t do n=n+take(t,i) end
    return n
end
print(scan(x),scan(z))
local function outside(t,n,k)
    local s=0
    for i=1,n do s=s+t[i+k] end
    return s
end
local map=setmetatable({1,2,3},mt)
map[math.mininteger]=99
print(outside(map,1,math.maxinteger),hits)
print(outside(map,3,-1),hits)
