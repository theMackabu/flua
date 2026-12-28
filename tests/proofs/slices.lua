local s=arg[1] or "prefix [+123] middle [-42] suffix"
local i=math.tointeger(arg[2]) or -2
local head=s:sub(1,i)
local tail=s:sub(i)
local a,b=tail:byte(i)
local c=head:byte()
print(head,tail,a,b,c,type(a),math.type(c))
local empty=s:sub(8,3)
local miss=empty:byte()
print(#empty,miss)
for part in s:gmatch("%[[^%]]+%]") do
    local text=part:sub(2,-2)
    local n=tonumber(text,10)
    local f=math.tointeger(text)
    print(#text,text,n,f,n==f,math.type(f))
    if n then print(n%19) end
end
local digits=s:match("(%d+)")
print(math.tointeger(digits))
