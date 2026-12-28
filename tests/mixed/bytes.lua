local function scan(text)
    local sum=0
    for i=1,#text do sum=(sum+text:byte(i))&0xffffffff end
    return sum
end
local function read(s,n)
    local total=0
    for i=1,n do total=total+string.byte(s,i) end
    return total
end
local function length(s)
    local i,n=1,0
    while i<=#s do
        n=n+s:byte(i)+s:len()
        i=i+1
    end
    return n
end
local value="a\0\255\128!λ🙂"
print(scan(value),scan(""),length(value),read(value,#value))
print((pcall(read,value,#value+1)))
local old=string.byte
local hits=0
string.byte=function(s,i) hits=hits+1;return i end
print(scan(value),read(value,#value),hits)
string.byte=old
print(scan(value),read(value,#value),hits)
local saved=getmetatable("")
debug.setmetatable("",{__index=function(s,k)
    hits=hits+1
    if k=="byte" then return function(s,i) return old(s,i)+1 end end
    return string[k]
end})
print(scan(value),read(value,#value),hits)
debug.setmetatable("",saved)
local switched=coroutine.create(function()
    string.byte=function(t,i) return coroutine.yield(i) end
    local result=scan("ab")
    string.byte=old
    return result
end)
print(coroutine.resume(switched))
print(coroutine.resume(switched,9))
collectgarbage()
print(coroutine.resume(switched,20))
print(scan(value),length(value))
local t=setmetatable({}, {__len=function() return 3 end, __index={byte=function(t,i)return i+7 end}})
print(scan(t))
