local n=math.tointeger(arg[1]) or 1200
local t=1
local steps=coroutine.wrap(function()
    for i=1,n do
        coroutine.yield(i*t)
        t=t+1
    end
end)
local s=0
for x in steps do
    s=s+x
    if x>=30 then break end
end
print(s,t,steps(),t)
local state=coroutine.wrap(function()
    local seed=3
    for i=1,n do
        local u,w=coroutine.yield(seed,i)
        seed=w+i
    end
end)
local j=0
for k,v in state do j=j+k+v end
print(j)
local scale=2
local delayed=coroutine.wrap(function()
    local x=1
    for i=1,n do
        coroutine.yield(x)
        x=x+scale
    end
end)
local r=0
for v in delayed do
    r=r+v
    scale=scale+1
end
print(r)
