local n=math.tointeger(arg[1]) or 55
local v,mirror={},{}
for i=1,n do
    v[i]=i*19-i*i
    mirror[i]=0
end
local s=0
for i=2,#v-1 do
    s=s+v[i-1]+v[i]*3+v[i+1]
end
for i=1,#v do mirror[#v-i+1]=v[i] end
local t=0
for i=#v-2,2,-2 do
    mirror[i]=mirror[i-1]+v[i+2]
    t=t+mirror[i]
end
local u=0
for i=1,#v do
    for j=1,i do u=u+v[j] end
end
print(s,t,u,#v)
