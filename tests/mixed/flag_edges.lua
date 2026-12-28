local n=tonumber(arg[1]) or 92
local holes,step={},{}
for i=1,n do
    if i%3==0 then holes[i]=true end
end
for i=2,n,2 do step[i]=false end
for i=1,8 do print(i,holes[i],step[i]) end
local flags={}
for i=1,n do flags[i]=true end
local ok,err=pcall(table.concat,flags)
print(ok,type(err))
for i=1,n do
    if i%2==1 then flags[i]=i end
end
print(flags[1],flags[2],flags[3])
local function invalid(step)
    for j=1,n,step do flags[j]=false end
end
print((pcall(invalid,0)))
