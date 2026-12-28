local n=math.tointeger(arg[1]) or 601
local shared={x=5}
local t,other={},{}
for i=1,n do
    t[i]=shared
    shared.x=shared.x+i
end
for i=1,n do other[i]={x=i} end
for i=1,n do
    if i%2==0 then other[i].x='changed' end
end
print(#t,shared.x,t[1]==t[n])
print(other[1] and other[1].x,other[2] and other[2].x)
local v={}
for i=1,n do v[i]=setmetatable({y=i},{__index={x=i+1}}) end
local total=0
for i,p in ipairs(v) do total=total+p.x end
print(total,#v)
