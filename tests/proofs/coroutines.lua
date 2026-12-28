local thread,isMain=coroutine.running()
print(type(thread),isMain,coroutine.status(thread),coroutine.isyieldable())
local function generator(initial, ...args)
    local self,main=coroutine.running()
    print(main,coroutine.status(self),coroutine.status(thread),coroutine.isyieldable(),args[1])
    local value=initial
    local function add(n) value=value+n; return value end
    local a,b,c=coroutine.yield(add, self, value)
    print(a,b,c,value)
    local old=coroutine.yield(value,value*2)
    return value+old,add
end

local co=coroutine.create(generator)
print(type(co),coroutine.status(co),coroutine.isyieldable(co))
local ok,add,alias,value=coroutine.resume(co,10,"hello")
print(ok,alias==co,value,add(7),coroutine.status(co))
print(coroutine.resume(alias,1,nil,3))
local done,total,returned=coroutine.resume(co,13)
print(done,total,returned==add,add(1),coroutine.status(alias))
print(coroutine.resume(co))
print(coroutine.close(co))

local function producer()
    for i=1,5 do coroutine.yield(i*i) end
    return 0
end
local one=coroutine.wrap(producer)
local two=coroutine.wrap(producer)
print(type(one),one==two)
for i=1,6 do print(one(),two()) end

local trace=""
local task=coroutine.create(function()
    local a <close> = setmetatable({},{__close=function(_,e) trace=trace.."a"; assert(e==nil) end})
    local b <close> = setmetatable({},{__close=function() trace=trace.."b" end})
    coroutine.yield(42)
    trace=trace.."never"
end)
print(coroutine.resume(task))
print(coroutine.close(task),trace,coroutine.status(task))
print(coroutine.resume(task))

local child=coroutine.create(function() return coroutine.yield("one","two") end)
local parent=coroutine.create(function()
    print(coroutine.resume(child))
    return coroutine.resume(child,7,8,9)
end)
print(coroutine.resume(parent))

local echo=coroutine.create(function(a)
    local b=coroutine.yield(a)
    return b
end)
print(coroutine.resume(echo,arg[1]))
print(coroutine.resume(echo,arg[2]))
