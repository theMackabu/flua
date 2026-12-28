local function dot(t,n)
    local value=0
    for i=1,n do value=value+t[i]*t.factor end
    return value
end
local data={factor=7}
for i=1,8192 do data[i]=i%17 end
local defaults=setmetatable({},{__index=data})
local view=setmetatable({[12]=0},{__index=defaults})
assert(collectgarbage("count")>0)
local result=0
for i=1,tonumber(arg[1]) or 110 do
    data.factor=i%7
    result=result+dot(view,8192)
end
print(result)
