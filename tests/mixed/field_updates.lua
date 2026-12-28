local function update(t,n,limit)
    for i=1,n do
        t.x=t.x+1
        t.y=t.y+t.x//(limit-i)
    end
end
for _,limit in ipairs{300,200,2,1,0} do
    local t={x=2,y=17}
    local ok=pcall(update,t,200,limit)
    print(ok,t.x,t.y)
end
local direct={x=3,y=5}
local function change(n)
    for i=1,n do direct.x=direct.x+i;direct.y=direct.y*3-direct.x end
end
change(22)
print(direct.x,direct.y)
change(0)
print(direct.x,direct.y)
local function nested(t,n)
    for i=1,n do
        for j=i,n do t.x=t.x+t.y*j end
        t.y=t.y+i
    end
end
local real={x=1.0,y=0.125}
nested(real,32)
print(real.x,real.y)
local hits=0
local obj=setmetatable({},{
    __newindex=function(t,k,v) hits=hits+1;rawset(t,k,v) end,
    __index=function(t,k) hits=hits+1;return k=="x" and 12 or 22 end
})
update(obj,3,100)
print(obj.x,obj.y,hits)
local function aliases(a,b)
    for i=1,20 do a.x=a.x+b.x end
end
local a,b={x=3},{x=1}
aliases(a,a)
print(a.x)
aliases(a,b)
print(a.x,b.x)
local c={x=1,y=2}
local seen=0
debug.sethook(function()
    if c.x==4 then c.y=900;seen=seen+1 end
end,"l")
update(c,30,100)
debug.sethook()
print(c.x,c.y,seen)
local s={x=0.0}
local function advance(t,n)
    local counter=1
    while counter<=n do
        t.x=t.x+counter/4
        counter=counter+1
    end
end
advance(s,120)
print(s.x)
