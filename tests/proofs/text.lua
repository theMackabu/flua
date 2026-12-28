local s=arg[1] or "FallBack"
local label=arg[2] or "ok"
local n=math.tointeger(arg[3]) or 10
local bound=s:sub(2,-2)
local headline=label:upper()..": "..s:lower()
print(headline,headline:len(),bound,bound:reverse())
print(s:sub(-4),s:sub(0,3),s:sub(-500,500),s:sub(8,2))
print(("one"):sub(-n),s:sub(1,n):rep(3,"\0"))
local name=s.."\0"..label
local checksum=0
for i=1,#name do
    checksum=(checksum*31+name:byte(i))&0xffffffff
end
print(checksum,#name,rawlen(name))
print("number "..n, tostring(n*3),tostring(n/8),tostring(arg[5]))
for i,v in ipairs(arg) do print(("arg"..i)..":"..v:upper()) end
if label=="ok" then print(("["..label.."]"):upper()) else print("other: "..label) end
if s:lower()<"z" then print("before") end
print(name, #headline)
