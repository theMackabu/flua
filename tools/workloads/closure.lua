local factor=17
local params={offset=31}

local function apply(x,a)
    return (x*factor+params.offset) ~ a
end

local function batch(n)
    local result=0
    for i=1,n do result=apply(i,result) end
    return result
end
local n=tonumber(arg[1]) or 400000
assert(collectgarbage("count")>0)
for i=1,3 do
    print(batch(n))
    factor=factor+i
    params.offset=params.offset+5
end
