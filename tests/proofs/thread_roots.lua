collectgarbage("stop")
local weak=setmetatable({},{__mode="v"})
local keys=setmetatable({},{__mode="k"})
local function check()
    collectgarbage("collect")
    print(weak.item~=nil,weak.child~=nil,weak.thread~=nil,weak.tmp==nil)
end
local function outer(x)
    check()
    print("outer",x==weak.child)
end
local function work()
    local holder={value=8}
    weak.item=holder
    local function pause(x)
        weak.child=x
        local tmp={}
        weak.tmp=tmp
        tmp=nil
        coroutine.yield({value=14})
        return x.value
    end
    local n=pause({value=3})
    return holder.value+n
end
local co=coroutine.create(work)
weak.thread=co
keys[co]="alive"
check()
local ok,result=coroutine.resume(co)
print(ok,result.value,coroutine.status(co))
outer(weak.child)
print(coroutine.resume(co))
check()
print(keys[co])
co=nil
check()
print(next(keys)==nil)

local wrap=coroutine.wrap(function()
    local t={}
    weak.item=t
    weak.thread=coroutine.running()
    coroutine.yield(34)
    return t
end)
weak.wrapper=wrap
print(wrap())
check()
local retained=weak.thread
wrap=nil
check()
print(weak.wrapper==nil,weak.thread==retained)
retained=nil
check()

local worker=coroutine.create(function()
    local pinned={number=33}
    weak.item=pinned
    local function replace(x) pinned=x end
    coroutine.yield(replace)
    print(pinned.number)
end)
local ok,replace=coroutine.resume(worker)
check()
replace({number=42})
check()
print(coroutine.resume(worker))

local function hold(...)
    weak.item=...
    check()
    print(weak.item~=nil)
end
hold({})
check()
