local n=math.tointeger(arg[1]) or 19
local y=coroutine.yield
local stream=coroutine.wrap(function()
    local a,b=0,1
    for i=1,n do
        y(i,a)
        a,b=b,a+b
    end
end)
local s=0
for k,v in stream do s=(s+k*v)~v end
print(s)

local backwards=coroutine.wrap(function(start,finish)
    for i=start,finish,-2 do
        coroutine.yield(i,i*i,2.25*i)
    end
end)
local a,b,c=0,0,0.0
for j,square,real in backwards,n,1 do
    a,b,c=a+j,b+square,c+real
end
print(a,b,c)

local scale=3
local gen=coroutine.wrap(function()
    for i=1,n do coroutine.yield(scale*i) end
end)
local total=1
for v in gen do
    total=total+v
    scale=scale*3
end
print(scale,total)

local function squares(last)
    for i=1,last do coroutine.yield(i,i*i) end
end
local values={}
for i,v in coroutine.wrap(squares),n do values[i]=v end
local result=0
for i,v in ipairs(values) do result=result+v end
print(result,#values)
