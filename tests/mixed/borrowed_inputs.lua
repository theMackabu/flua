local function hash(s,i)
    return s:byte(i)+s:len()+string.byte(s)
end
local function length(s) return #s end
local function head(s) return string.byte(s) end
local function tail(s) return s:byte(-1) end
local function lookup(t,i)
    if i<0 then return t[-i], nil end
    return t[i]*2
end
local function record(p)
    if p.x>p.y then return p.y,true end
    return p.x,false
end
local slice="abc"
local function captured(i) return slice:byte(i) end
local function checksum(s)
    local total=0
    for i=1,#s do total=total+s:byte(i) end
    return total
end
local a={43,212,4}
for i=1,4 do
    print(hash("ab\0d",i),length("hello"),head("hello"),tail("hello"))
    print(lookup(a,2),lookup(a,-1),record({x=2,y=3}),checksum("xy\0"))
end
print(select("#",tail("")),select("#",head("")))
print(length(setmetatable({},{__len=function() return 99 end})))
print(record(setmetatable({x=3},{__index=function() return 4 end})))
print(lookup(setmetatable({2},{__index=function() return 42 end}),3))
print(captured(1))
slice="DEF"
print(captured(-1))
local old=string.byte
string.byte=function() return -12 end
print(head("abc"),tail("abc"),hash("abc",1),checksum("ok"),captured(1))
string.byte=old
print(hash("abc",-1))
local worker=coroutine.create(function()
    local proxy=setmetatable({1},{__index=function() return coroutine.yield("wait") end})
    print(lookup(proxy,2))
end)
print(coroutine.resume(worker))
print(coroutine.resume(worker,23))
