local v=arg[1] or " x=3 y=245 0=9 a=3 % \0ab=4!"
local n=math.tointeger(arg[2]) or 2
local s,count=v:gsub("()(%a+)=(%d+)()", "%%[%1..%4]%3:%2(%0)%1", n)
print(s,count,#s)
print(v:gsub("(%a+)=(%d+)","%2:%1"))
print(v:gsub("^%s+","->"))
print(v:gsub("%s+","_"))
print(v:gsub(".-=",""))
local _,k=v:gsub("(%d)","")
print(k)
local joined=(v.."="..v):upper()
local swapped,k=joined:gsub("([A-Z]+)=(%d+)","%2:%1")
print(k,swapped:sub(-8))
for word in v:gmatch("%a+") do
    local quoted,n=word:gsub(".","%%%0")
    print(n,quoted)
end
