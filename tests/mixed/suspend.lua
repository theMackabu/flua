local function calc(a,b) return a*b+2 end
local function read(a,b) return a.score+b.score end
local function add(a,b) return a+b end
local calls=0
local proxy=setmetatable({},{
    __index=function(self,key)
        calls=calls+1
        local v=coroutine.yield("missing",key)
        return calc(v,2)
    end,
    __add=function(a,b)
        calls=calls+1
        local v=coroutine.yield("plus",b)
        return calc(v,3)
    end
})
local worker=coroutine.create(function()
    local left=read(proxy,{score=3})
    local right=add(proxy,4)
    return left, right, calc(left,right)
end)
print(coroutine.resume(worker))
local info=debug.getinfo(worker,2,"f")
print(info and info.func==read)
proxy.score=100
collectgarbage("collect")
print(coroutine.resume(worker,5))
collectgarbage("collect")
print(coroutine.resume(worker,6))
print(calls,coroutine.status(worker),read(proxy,{score=8}))
local function pair(a,b) return a+b,a*b end
print(coroutine.resume(coroutine.create(pair),6,7))
