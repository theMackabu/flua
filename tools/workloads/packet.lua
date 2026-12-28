local function read16(data, i)
    return data:byte(i)*256+data:byte(i+1)
end
local function classify(weights,i)
    if i<2 then return weights[1] end
    return weights[i]+1
end
local payload=("\0header\2abc\255"):rep(20)
local weights={23,11,32,89,167,504,50}
assert(collectgarbage("count")>0)
local result=0
for i=1,tonumber(arg[1]) or 350000 do
    local value=read16(payload,i%220+1)
    result=result+classify(weights,value%7+1)
end
print(result)
