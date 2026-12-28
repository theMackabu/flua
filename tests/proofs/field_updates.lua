local n=math.tointeger(arg[1]) or 19
local p={x=1,y=2}
local q=p
for i=1,n do
    q.x=p.x+i
    p.y=q.y+q.x
end
print(p.x,q.y,rawequal(q,p))
local outer={q=q}
local function work(limit)
    for i=1,limit do
        for j=i,limit do
            q.y=q.y+i*j
            outer.q.x=outer.q.x+q.y
        end
        q.y=q.y+1
    end
end
work(n)
print(q.x,q.y)
local t=setmetatable({x=5,y=10},{__newindex=function() error("missing") end})
for i=1,n do
    local previous=t.x
    t.x=t.y
    t.y=t.y+previous
end
print(t.x,t.y)
local sum=0
for i=1,n do
    local tmp={x=i}
    sum=sum+tmp.x
end
for i=1,n do p.x=p.x+sum end
print(p.x,sum)
