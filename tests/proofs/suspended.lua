local function helper(x)
    local r=coroutine.yield("first",x)
    local more=coroutine.yield("again",x,r)
    return r+more,more-1
end
local function middle(start)
    local a,b=helper(start*3)
    local c=coroutine.yield("middle",a,b)
    return a+b+c
end
local function outer(n)
    local x=middle(n)
    return x*2,n
end
local task=coroutine.create(outer)
print(coroutine.resume(task,4))
print(coroutine.resume(task,6))
print(coroutine.resume(task,3))
print(coroutine.resume(task,9))
print(coroutine.status(task))

local log=""
local function guard(name)
    return setmetatable({name=name},{__close=function(obj) log=log..obj.name end})
end
local function deep()
    local first <close> = guard("1")
    coroutine.yield("wait")
end
local function parent()
    local other <close> = guard("2")
    deep()
end
local pending=coroutine.create(parent)
print(coroutine.resume(pending))
print(coroutine.close(pending),log)

local function body(n)
    local function inner()
        local function edit(k) n=n+k end
        local m=coroutine.yield(edit,n)
        n=n+m
        return n*2
    end
    local a=inner()
    return a,n
end
local co=coroutine.create(body)
local ok,fn,v=coroutine.resume(co,2)
print(ok,v)
fn(9)
print(coroutine.resume(co,3))
