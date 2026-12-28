local function accumulate(a,b,step,s)
    local before=type(s)
    for i=a,b,step do
        if i%7==0 then s=s-i
        elseif i%3==0 then break
        else s=s+i*i end
    end
    return s,before
end
print(accumulate(1,10,1,0))
print(accumulate(99,2,-2,0))
print(accumulate(0.25,2.0,0.125,0.0))
print(accumulate(1,0,1,0))
print(accumulate(9,12,1,"4"))
print(accumulate(3,10,1,{} )~=nil)
print(accumulate(math.maxinteger-2,math.maxinteger,1,0))
print(accumulate(math.mininteger+2,math.mininteger,-1,0))
print((pcall(accumulate,1,100,0,0)))

local function protected(n)
    local s=1
    local answer=type(n)
    for i=1,n do s=s+s//(n-i) end
    return s,answer
end
local ok,err=pcall(protected,31)
print(ok,err:find("divide by zero",1,true)~=nil)
print(protected(0))

local function changing(limit)
    local s=0
    for i=1,limit do s=s+i end
    return s,tostring(limit)
end
local hits=0
debug.sethook(function()
    if debug.getinfo(2,"f").func==changing then
        hits=hits+1
        if hits==4 then
            for i=1,8 do
                if debug.getlocal(2,i)=="s" then debug.setlocal(2,i,200) end
            end
        end
    end
end,"l")
print(changing(20))
debug.sethook()
print(hits,changing(20))

local calls=0
local v=setmetatable({}, {__add=function(_,n)
    calls=calls+1
    return coroutine.yield("add",n)
end})
local co=coroutine.create(function() return accumulate(1,10,1,v) end)
print(coroutine.resume(co))
collectgarbage()
print(coroutine.resume(co,6))
print(calls)

local function nested(limit)
    local who=tostring(limit)
    local s,t=7,21
    for i=1,limit do
        for j=i,limit,2 do
            s,t=t,s+(j%5)
        end
    end
    return s,t,who
end
print(nested(53))
local use=9
local function capture(n)
    local y=0
    for i=1,n do y=y+use*i end
    return type(y),y
end
print(capture(1000))
use=11.5
print(capture(2000))

local function joined(n)
    local s=1
    local function peek() return s end
    for k=1,10 do
        if debug.getupvalue(joined,k)=="use" then
            debug.upvaluejoin(joined,k,peek,1)
        end
    end
    for i=1,n do s=s+use end
    return s,peek()
end
print(joined(15))
