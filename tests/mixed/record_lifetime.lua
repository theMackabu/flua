local function record(x,y)
    local p={x=x,y=y}
    local q={p.x+3,p.y-2}
    return q[1]*q[1]+q[2]*q[2]
end
local n=tonumber(("351"):match("%d+"))
local total=0
for i=1,n do total=total+record(i%17,i%29) end
print(total)
local sum=0
for i=1,n do
    local a={x=i,y=i*3}
    local b={a.x+1,a.y}
    local c=b
    b[1]=b[1]+3
    if i%2==0 then c[2]=c[1]+i end
    sum=sum+b[1]+c[2]
end
print(sum)
local refs={}
for i=1,n do refs[i]={i} end
print(refs[1][1],refs[n][1],refs[1]~=refs[n])
