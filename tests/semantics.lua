local function fact(n)
    if n <= 1 then return 1 end
    return n * fact(n - 1)
end
local function power(x, n)
    local acc = x
    for i = 2, n do acc=acc*x end
    return acc
end
local function show(x)
    if type(x)=="number" then return 1 elseif type(x)=="nil" then return 2 else return 3 end
end
print(fact(10), power(3,4), power(1.5,3))
local function add(a,b) return a+b end
local z = nil
if true then z=4 end
local y = 100
y = 2.5
print(add(z, y), show(z), show(y), show(false), show(nil))
print(-7//3,-7%3,7//-3,7%-3,(-1.0)%3,2^3^2,-2^2)
print(math.abs(-4),math.abs(-4.5),math.floor(4.35),math.ceil(-5.5),math.sqrt(81))
local t = {foo="value", first=5, [true]=3, [false]=0, [3]=true, 7, 8}
print(t.foo,t[true],t[false],t[3],#t)
t[1],t[2] = t[2],t[1]
t.foo=nil
print(t.foo,t[1],t[2],type(t),type(t[2]),type(nil))
local s = "test"
do local s=s.."?" print(s) end
print(s, #s, #"é")
print(1 == 1.0, 1 ~= nil, nil==false, "a"<"b", 0 and 4, 1 or 2, true and false, false or nil)
print(9007199254740993 == 9007199254740992.0, 9007199254740993 > 9007199254740992.0)
local idx=0
for i=0x7ffffffffffffffe,0x7fffffffffffffff do idx=idx+1 end
for i=0x8000000000000001,0x8000000000000000,-1 do idx=idx+1 end
print(idx)
local function once(a)
    print(a)
    return a
end
print(false and once(2), true or once(3))
print(once(4),once(5))
local long = [=[
alpha]]beta
gamma]=]
print(long, #long, long >= "alpha", long ~= "gamma")
local k = 0
repeat
    local before = k
    k = k + 1
until before == 4
repeat
    if k > 3 then break end
    k = k + 2
until false
print(k)
local function find(x)
    repeat
        if x == 7 then return x end
        x = x + 1
    until x > 10
    return nil
end
print(find(4), find(8))
