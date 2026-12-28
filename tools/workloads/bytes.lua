local function scan(text)
    local sum=0
    for i=1,#text do sum=(sum+text:byte(i))&0xffffffff end
    return sum
end
local text=("Lua\0And·UTF8"):rep(tonumber(arg[1]) or 250000)
print(scan(text))
