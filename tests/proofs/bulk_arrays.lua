local n=math.min(20000,math.tointeger(arg[1]) or 513)
local a,flags,weights={},{},{}
for i=1,n do
    a[i]=(i*243+14)%123-54
    flags[i]=i%2==1
    weights[i]=i*0.25
end
local b=table.move(a,1,#a,1,{})
local copy=table.move(flags,1,#flags,1,{})
local alias=table.move(weights,1,#weights,1,{})
table.move(a,1,#a-1,2)
table.move(a,2,#a,1)
table.move(copy,1,#copy-3,4)
table.move(weights,3,#weights,1,alias)
table.sort(a)
table.sort(b,function(x,y)return x>y end)
local sum,k,s=0,0,0.0
for i=1,#b do
    sum=sum+((a[i]*i)~b[i])
    if copy[i]~=flags[i] then k=k+1 end
    s=s+alias[i]
end
print(sum,#b,k,s)
local t={}
for i=1,37 do t[i]=i*0x7fffffffffffffff end
table.sort(t)
print(table.concat(t,","))
table.sort(t,function(a,b)return a>b end)
print(table.concat(t,","))
