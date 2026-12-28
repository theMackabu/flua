local function reduce(t)
    local total=0
    for i,v in ipairs(t) do total=total+i*v end
    for k,v in pairs(t) do total=total+k+v end
    return total
end

local t={}
for i=1,1024 do t[i]=i%127 end
assert(collectgarbage("count")>0)
local sum=0
for i=1,tonumber(arg[1]) or 750 do sum=sum+reduce(t) end
print(sum)
