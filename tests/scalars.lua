local function scale(t, v)
    local alias = t
    alias[2] = t[1]*v
    return t[2] + 3
end
local t = {3,4, name="hi"}
print(t.name, scale(t,7), t[2], t[5], false, true, nil)
print("a\0b", print())
local function square(x) return x * x end
print(square(0x7fffffffffffffff), square(1.5))
local n = 0x8000000000000000
print(n, -n, -0.0, 0.25, 1.0, 1e20, 1e-200, 1.1234567890123456)
local function combine(a,b) return (a+b)*3 - (b-a)*2 end
print(combine(1,2), combine(1.5,2.0))
local a,b = print(1), print(2)
print(a,b)
local function sum(n)
    local s = 0
    for i=1,n do s = s + i end
    return s
end
print(sum(1000000), sum(-50))
local x = {2.5, 1.25, 7.75}
local z = 0.0
for i = #x, 1, -1 do z=z+x[i] end
print(z)
local steps=0
for i=0x7ffffffffffffffe,0x7fffffffffffffff do steps=steps+1 end
for i=0x8000000000000001,0x8000000000000000,-1 do steps=steps+1 end
for i=0,0x8000000000000000,0x8000000000000000 do steps=steps+1 end
print(steps)
local function series(a)
    if a < 2 then return a end
    return series(a - 2) + series(a - 1)
end
print(series(15))
