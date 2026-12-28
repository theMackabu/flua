local n=math.tointeger(arg[1]) or 91
local a,b={},{}
for i=1,n do
    a[i]=i%3~=0
    b[i]=i
end
local alias=a
local count,sum=0,0
for i=2,n do
    if a[i] then
        b[i]=0
        count=count+1
        for j=i,n,i do
            alias[j]=false
        end
    else
        b[i]=-i
    end
end
local flagged=0
for j=#alias,1,-1 do
    if alias[j] then flagged=flagged+1 end
    sum=sum+b[j]
end
print(n,#a,count,sum,flagged)
local flags={false,true,true,false,true}
for i=1,#flags do
    if i%2==1 then flags[i]=not flags[i] end
end
for i,v in ipairs(flags) do print(i,v,not v,v==true) end
local reverse={}
for i=n,1,-1 do reverse[i]=false end
for i=1,n do
    if i%2==1 then reverse[i]=true end
end
local odd=0
for i,bit in ipairs(reverse) do
    if bit then odd=odd+1 end
end
print(odd)
