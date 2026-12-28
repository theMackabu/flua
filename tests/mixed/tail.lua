local function factory(k)
    local function aux(n,x)
        if n==0 then return x,k end
        return aux(n-1,x+n*k)
    end
    return aux
end
local first,second=factory(3),factory(8)
print(first(100000,0))
print(second(10,1))
local slot
for i=1,4 do
    if debug.getupvalue(first,i)=="aux" then slot=i end
end
assert(slot)
debug.setupvalue(first,slot,second)
print(first(10,0))
local called=0
debug.setupvalue(first,slot,function(n,x) called=called+1; return n+x end)
print(first(10,0),called)
debug.setupvalue(first,slot,first)
print(first(10,0))
local function sum(n,s)
    if n<=0 then return s end
    return sum(n-1,s+n)
end
print(sum(50000,1))
print(sum(5,1.25))
print(sum(5,"1"))
local seen=0
debug.sethook(function(event)
    if event=="tail call" then seen=seen+1 end
end,"c")
print(sum(30,0))
debug.sethook()
print(seen)
local obj=setmetatable({}, {__add=function(_,x) return coroutine.yield(x) end})
local task=coroutine.create(function() return sum(5,obj) end)
print(coroutine.resume(task))
print(coroutine.resume(task,10))
