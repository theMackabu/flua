local function fib(n)
    if n < 2 then return n end
    return fib(n-1) + fib(n-2)
end
local old=fib
print(fib(12),fib(10.0))
fib=function(n) return 100+n end
print(old(3))
local function square(x) return x*x end
local obj=setmetatable({}, {__mul=function(a,b) return "overloaded" end})
print(square(3),square(1.5),square(obj),square("4"))
local hook_count=0
debug.sethook(function(event) if event=="call" then hook_count=hook_count+1 end end, "c")
print(square(11))
debug.sethook()
print(hook_count>0)
local function sum(n,s)
    if n==0 then return s end
    return sum(n-1,s+n)
end
print(sum(50000,0))

local function pause(a,b) return coroutine.yield("add") end
local function less(a,b) return coroutine.yield("compare") end
local mt = {__add=pause, __lt=less}
local co=coroutine.create(function()
    local x,y=setmetatable({},mt),setmetatable({},mt)
    local v=x+y
    return v,x<y
end)
print(coroutine.resume(co))
print(coroutine.resume(co,7))
print(coroutine.resume(co,true))

local weak=setmetatable({}, {__mode="v"})
do local x = {}; weak[1]=x end
collectgarbage("collect")
print(weak[1]==nil)
local u="a\0b"
print(#u,string.byte(u,2),utf8.len("αβγ"),("hello world"):match("%a+$"))
local function split(x, ...tail)
    local n = select("#",...)
    return x,tail[1],n,tail[n]
end
print(split("a", "b",nil,"c"))
local total=0
for i=0.25,1,0.25 do total = total+i end
print(total)
local counter = 0
::again::
counter = counter + 1
if counter < 3 then goto again end
print(counter)
local markers={}
do
    local guard <close> = setmetatable({}, {__close=function() markers[1]=true end})
end
print(markers[1])
