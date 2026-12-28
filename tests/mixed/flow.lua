local function gcd(a,b)
    while b ~= 0 do a,b = b,a%b end
    return a
end
local function choose(x,y)
    if x < 0 then return -x end
    if x==y then return x,y end
    return x+y
end
local function loop(a,b,c)
    local sum=0
    for i=a,b,c do
        if i%11==0 then break end
        if i<0 then sum=sum+i else sum=sum-i end
    end
    return sum
end
local function test(a,b)
    if a < b then return true,a+b end
    return false,nil
end
local function divide(x,y) return x//y,x%y end
print(gcd(42,60),gcd(999,9990),gcd(20,0))
print(choose(-7,9),choose(5,2),choose(11,11))
print(loop(34,-10,-1),loop(2,400,3))
print(test(7,9))
print(test(50,2))
print(divide(4,3))
print((pcall(divide,3,0)))
local function late(x,n)
    local t=x
    for i=1,n do
        t=t+(t//(n-i))
    end
    return t
end
local ok,err=pcall(late,9,10)
print(ok,err:match("divide by zero")~=nil,late(9,0))
print((pcall(loop,1,4,0)))
print(loop(math.maxinteger-4,math.maxinteger,1))
print(loop(math.mininteger+3,math.mininteger,-1))
print(loop(0,math.mininteger,math.mininteger))
local function compare(x,y)
    return x<y,x<=y,x==y,x~=y
end
for _,x in ipairs{math.maxinteger,math.mininteger,9007199254740993,1,0,-1} do
    for _,y in ipairs{0x1p63,-0x1p63,0.5,-0.5,0.0,math.huge,-math.huge,0/0,9007199254740992.0} do
        print(compare(x,y))
        print(compare(y,x))
    end
end
local function fraction(a,b,c)
    local n=0.0
    for i=a,b,c do n=n+i end
    return n
end
print(fraction(1.0,2.0,0.125),fraction(2.0,-1.0,-0.125))
local seen=0
debug.sethook(function()
    if debug.getinfo(2,"f").func==gcd then seen=seen+1 end
end,"l")
local answer=gcd(42,60)
debug.sethook()
print(answer,seen>0)
local count=0
local fake=setmetatable({}, {__lt=function()
    count=count+1
    return coroutine.yield("lt")
end})
local worker=coroutine.create(function() return test(fake,9) end)
print(coroutine.resume(worker))
print(coroutine.resume(worker,false))
print(count)
