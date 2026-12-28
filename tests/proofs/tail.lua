local function sum(n,a)
    if n<=0 then return a end
    return sum(n-1,a+n)
end
local function gcd(a,b)
    if b==0 then return a end
    return gcd(b,a%b)
end
local function rotate(n,a,b)
    if n==0 then return a-b end
    return rotate(n-1,b,a+b)
end
local function factory(k)
    local function step(n,r)
        if n<=0 then return r+k end
        return step(n-1,r+k*n)
    end
    return step
end
local one,two=factory(3),factory(7)
print(sum(2000000,0),sum(5000,0.0),sum(#arg,10))
print(gcd(65536,999),gcd(-99,330))
print(rotate(100000,2,3))
print(one(150000,4),two(100000,7))
