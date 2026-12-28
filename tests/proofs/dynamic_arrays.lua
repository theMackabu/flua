local n=tonumber(arg[1]) or 81
local x,y={},{}
for i=1,n do
    x[i]=i*i-5
    y[i]=2*i
end
local alias=x
local function dot(a,b)
    local total=0
    for i=1,#a do total=total+a[i]*b[i] end
    return total
end
local sum=0
for round=1,400 do
    sum=sum+dot(alias,y)
end
print(n, #x, rawlen(y),sum)
local reverse=0
for i=#y,1,-2 do
    alias[i]=alias[i]+i
    reverse=reverse+alias[i]
end
print(reverse,#alias)
local other={}
for i=1,#y do other[i]=y[i]/2 end
local f=0.0
for i=1,#other do f=f+other[i] end
print(f)
