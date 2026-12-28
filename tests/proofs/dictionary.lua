local hist,other={},{}
local text=arg[1] or "Red blue RED rEd blue,blue, GREEN"
local alias=hist
local count=0
for name in text:gmatch("%a+") do
    local key=name:lower()
    local prev=alias[key]
    if not prev then count=count+1 end
    hist[key]=(prev or 0)+1
    other[name:upper()]=(other[name:upper()] or -1)+1
end
local a,b,c=hist.red,hist.blue,hist.absent
print(a,b,c,not a,not c,type(a),type(c),math.type(a),math.type(c))
print(a==3,b==1,a==c,c==nil,a~=nil)
if hist.red then print("red") end
if hist.absent==nil then print("no absent") end
hist.red=0
print(count,a,alias.red,alias.red or 13,a or -1,c or 0,other.BLUE,#hist)
local before=hist.red
for i=1,700 do
    local k="key."..i
    alias[k]=i*i
end
hist.red=-41
print(alias["key.141"],before,hist.red,alias["key.700"])
local values={}
local bytes="first=:1 A=23 =4;A=8;ZZ=79"
for key,value in bytes:gmatch("(%a*)=(%d+)") do
    values[key]=tonumber(value,10)
end
print(values[""], values.A,values.ZZ,values.other)
local keys={}
for word in ("a\0b,a,c\0d,a\0b,\255,\0,"):gmatch("([^,]+),") do
    keys[word]=(keys[word] or 0)+1
end
print(keys["a\0b"],keys["a"],keys["c\0d"],keys["\255"],keys["\0"],keys[""])
