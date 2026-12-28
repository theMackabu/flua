local function count(n)
    local s, i = 0, 1
    while i < n do
        if i % 7 == 1 then s=s+1
        elseif i % 3 == 2 then s=s+3
        else s=s-1 end
        i=i+1
    end
    return s
end
local function gcd(a,b)
    while b~=0 do a,b=b,a%b end
    return a
end
local function triangular(n)
    local s=0
    repeat
        s=s+n
        n=n-1
    until n<=0
    return s
end
local function mix(a,b)
    if a < b then return 1 elseif a == b then return 0 end
    return -1
end
local function sum(n)
    local t=0
    for i=1,n do
        if i%23==0 then break end
        t=t+i*i
    end
    return t
end
local function floats()
    local s=0.0
    for x=1.0,-1.0,-0.125 do s=s+x*x end
    return s
end
print(count(200000),count(0),count(#arg))
print(gcd(42,60),gcd(999,9990),gcd(20,0),gcd(-100,16))
print(triangular(1000),triangular(-2),sum(1000000),sum(0),floats())
print(mix(9007199254740993,9007199254740992.0),mix(-1,-1.0),mix(-1.5,-1))
print(mix(math.maxinteger,0x1p63),mix(math.mininteger,-0x1p63))
