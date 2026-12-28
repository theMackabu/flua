local n=math.tointeger(arg[1]) or 1101
local original={x=9,y=3}
local p=original
local sum=0
for i=1,n do
    local old=p
    p={x=old.y+1, y=old.x+old.y+i}
    sum=sum+old.x+p.y
end
print(original.x,original.y,p.x,p.y,sum)

local vector={}
vector.__index=vector
local function vec(x,y)
    return setmetatable({x=x,y=y},vector)
end
function vector.__add(a,b)
    return vec(a.x+b.x,a.y+b.y)
end
function vector:length2() return self.x*self.x+self.y*self.y end
local before=vec(3.0,-4.0)
local current=before
local delta=vec(0.5,-0.25)
for i=n,1,-2 do current=current+delta end
print(before:length2(),current.x,current.y,current:length2())
