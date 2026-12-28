local p,q = {}, {label="data"}
local r=p
for i=1,4096 do
    p[i]=i*i-5
    q[i]=i/4
    r[i]=p[i]+1
end
local total=0.0
for i=#p,1,-3 do
    total=total+r[i]*q[i]
    p[i]=r[i]~3
end
print(total,#r,#q,p[1],r[4096],q[4097],q.label)
local a={3,2,5,1}
local b={7,3,9,8}
for i=1,4 do a[i]=a[i]+b[i]*2 end
local c={}
for i=2048,1,-1 do c[i]=i end
c[1]=99
local function get(t) return t[1],#t,t[2048] end
print(a[1],a[4],get(c))
local x=0
for i=1,4 do
    for j=1,4 do
        x=x+a[i]*b[j]
    end
end
print(x)

local sums=17
for i=-25,500 do
    for j=1,i do
        sums=(sums+(i~j))%100003
    end
end
print(sums)
