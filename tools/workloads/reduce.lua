local n=tonumber(arg[1]) or 100000
local a,b={},{}
for i=1,n do a[i]=i%13; b[i]=(i-20)%7 end
local function dot(x,y)
    local v=0
    for i=1,#x do v=v+x[i]*y[i] end
    return v
end
local total=0
for _=1,75 do total=total+dot(a,b) end
print(total)
