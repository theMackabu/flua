local function distance(x,y)
    local p={x=x,y=y}
    local q={p.x+3,p.y-2}
    return q[1]*q[1]+q[2]*q[2]
end
local n=tonumber(arg[1]) or 300000
local total=0
for i=1,n do total=total+distance(i%17,i%29) end
print(total)
