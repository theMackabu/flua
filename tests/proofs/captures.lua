local function make(start)
    local value = start
    return function(delta) value = value + delta; return value end,
           function() return value end
end
local step, peek = make(18)
local second = make(0)
print(step(3), peek(), step(20), peek(), second(5))

local saved = {}
for i=1,6 do
    local x=i*2
    saved[i]=function(d) x=x+d; return x end
end
print(saved[1](3),saved[4](4),saved[1](2))
local t = {5,6,7}
t.self=t
local function update() t[2]=t[1]+t[3]; return t[2] end
print(t==t.self,t=={},update(), t.self[2])
local function triple(n) return n, n+1, n+2 end
local function forward(f,n) return f(n) end
local a,b,c = forward(triple,5)
print(a,b,c,forward(triple,8))
local square=function(n) return n*n end
local sum = 0
for i,v in ipairs(t) do sum=sum+v end
for i=-10000,10000 do
    if i%-3==0 then
        sum=sum+square(i)
    else
        sum=sum-i//-3
    end
end
print(sum)
