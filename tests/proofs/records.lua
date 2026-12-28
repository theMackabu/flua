local n=math.tointeger(arg[1]) or 10000
local function score(x,y)
    local a={x=x,y=y}
    local b={a.x*3,a.y+1}
    return b[1]+b[2],#b
end
local s=0
for i=1,n do
    local t={i,x=i+3}
    local q=t
    t[1]=i*2
    local x,y=score(q[1],t.x)
    s=s+x+y
end
print(s)
local a=0
for i=1,5000 do
    local t={i,i+1}
    t.self=t
    if t.self==t then a=a+t[1] end
end
print(a)
