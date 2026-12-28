local n=math.tointeger(arg[1]) or 5000
local points={}
for i=1,n do
    points[i]={x=i,y=i*i,even=i%2==0}
end
local sum=0
for i=1,n do
    local p=points[i]
    if p.even then p.y=p.y+1 end
    local q=points[i]
    q.x=q.x+p.y
    sum=sum+p.x+q.y
end
for i,v in ipairs(points) do
    sum=sum+v.x-v.y
end
print(sum,#points)

local values={}
for i=1,n do
    local t={i,i+1,k=0.125*i}
    local old=t
    values[i]=t
    old[1]=t[1]+old[2]
    values[i].k=old.k+0.5
    sum=sum+t[1]+#t
end
local k=0.0
for i,v in ipairs(values) do
    v[2]=v[2]+1
    k=k+v.k
    sum=sum+values[i][1]+v[2]+#v
end
print(#values,sum,k)

local fixed={}
for i=1,400 do fixed[i]={x=i,y=-i} end
local third=fixed[3]
third.x=third.x+10
fixed[3].y=fixed[3].x+100
print(fixed[3].x,third.y,fixed[2].x)
