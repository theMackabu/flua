local function length(x,y) return math.sqrt(x*x+y*y) end
local function maximum(x,y) return math.max(x,y) end
local function rem(x,y) return math.fmod(x,y) end
local function choose(a,b) return math.min(a,b,10) end
local function sum(n)
    local total=0.0
    for i=1,n do total=total+math.sqrt(i*i)+math.abs(-i) end
    return total
end
print(length(3,4),length(3.0,4),length("3",4))
print(sum(50),math.type(maximum(1,1.0)),choose(-1,-2))
print(rem(-7,3),rem(10.5,3),rem(math.mininteger,-1),(pcall(rem,3,0)))
local saved=math.sqrt
local calls=0
math.sqrt=function(x) calls=calls+1;return x+2 end
print(length(3,4),sum(3),calls)
math.sqrt=nil
local original=getmetatable(math)
setmetatable(math,{__index=function(_,k)
    assert(k=="sqrt")
    calls=calls+1
    return saved
end})
print(length(3,4),sum(5),calls)
setmetatable(math,original)
math.sqrt=saved
print(length(6,8),sum(10),calls)
local alternative=load("return function(x) return x+7 end")()
math.sqrt=alternative
print(length(6,8))
math.sqrt=saved
local proxy=setmetatable({},{__index=function(t,k)
    return coroutine.yield(k)
end})
local function with_env(env)
    local _ENV=env
    return function(x) return math.sqrt(x) end
end
local wrapped=with_env({math=math})
print(wrapped(81))
local co=coroutine.create(with_env(proxy))
print(coroutine.resume(co,64))
print(coroutine.resume(co,math))
