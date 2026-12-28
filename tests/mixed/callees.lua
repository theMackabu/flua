local function plus(a,b) return a+b end
local function reduce(n)
    local s=0
    for i=1,n do s=plus(i,s) end
    return s
end
local original=plus
print(reduce(100))
local mutations=0
local function sub(a,b) mutations=mutations+1; return b-a end
local slot
for k=1,5 do if debug.getupvalue(reduce,k)=="plus" then slot=k end end
assert(debug.setupvalue(reduce,slot,sub))
print(reduce(15),mutations)
plus=assert(load(string.dump(original)))
print(reduce(3))
plus=assert(load("return function(i,s) return i*3+s end"))()
print(reduce(15))
plus=setmetatable({}, {__call=function(_,a,b) return a*2+b end})
print(reduce(12))
plus=original
print(reduce(10))

local function point(a,b) return a.x*b.x + a.y*b.y end
local left={x=2,y=9}
local right={x=3,y=8}
local function dot(n)
    local d=0
    for i=1,n do d=d+point(left,right) end
    return d
end
print(dot(4))
right.x=7
print(dot(4))
left.x=nil
local misses=0
setmetatable(left,{__index=function(_,k)
    misses=misses+1
    return misses
end})
print(dot(10),misses)
left.x=8
print(dot(10),misses)
right.x=setmetatable({}, {__mul=function(a,b) return coroutine.yield(a) end})
local worker=coroutine.create(function() return dot(2) end)
print(coroutine.resume(worker))
print(coroutine.resume(worker,5))
collectgarbage()
print(coroutine.resume(worker,10))
right.x=10

local function split(a,b) return a+b,a-b end
local function pairsum(n)
    local total=0
    for i=1,n do local s,d=split(i,total); total=s+d end
    return total
end
print(pairsum(200))
split=function(a,b) return a*b,1 end
print(pairsum(7))
local calls=0
debug.sethook(function()
    local fn=debug.getinfo(2,"f").func
    if fn==point or fn==plus then calls=calls+1 end
end,"c")
print(reduce(12),dot(11))
debug.sethook()
print(calls)
local function almost(a,b) return b//(a-9) end
local function late(n)
    local value=1
    for i=1,n do value=almost(i,value) end
    return value
end
print(late(3),(pcall(late,12)))

local function factory(k)
    local function helper(x) return x*k end
    return function(n)
        local total=0
        for i=1,n do total=total+helper(i) end
        return total
    end
end
local a,b=factory(3),factory(17)
print(a(10),b(8),a(12))
