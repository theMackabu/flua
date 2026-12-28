local vector={}
vector.__index=vector
local function vec(x,y)
    return setmetatable({x=x,y=y},vector)
end
function vector.__add(p,q) return vec(p.x+q.x,p.y+q.y) end
function vector.__mul(p,n) return vec(p.x*n,p.y*n) end
function vector.__len(p) return p.x*p.x+p.y*p.y end
function vector.__call(p,x) return p.x+x,p.y-x end
function vector:adjust(y)
    self.x=self.x+y
    self.y=self.y-y
end
function vector:plain() return {x=self.x,y=self.y} end
local shared=vec(2,3)
local n=tonumber(arg[1]) or 300
local total=0
for i=1,n do
    local point=vec(i,7)
    local other=point*3+shared
    other:adjust(i)
    local p=other:plain()
    local a,b=other(i)
    total=total+#other+p.x+p.y+a-b
end
print(total,shared.x,shared.y)
local k=2
local function scale(v) return v*k end
local function pair(x)
    local item={base=x}
    rawset(item,"x",scale(item.base))
    return item
end
for j=1,n do
    local p=pair(j)
    k=k+1
    total=total+p.x
end
print(k,total)
