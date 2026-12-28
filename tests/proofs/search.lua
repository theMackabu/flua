local text=arg[1] or "a=one; 12;word=456; name=abc \0xyz=42"
local init=math.tointeger(arg[2]) or 1
local a,b,start,k,v,last=text:find("()(%a+)=(%d+)()",init)
print(a,b,start,k,v,last)
if a then
    print(b-a+1,text:sub(a,b),k:upper(),#v,last-start)
else print("missing") end
print(a,b,k,v,type(k),type(b))
local key,value=text:match("(%a+)=(%a+)",init)
if key then print(key:upper(),value:reverse()) end
print(key,value,key=="a",value~=nil)
local label=text:match("(%a+)") or "(none)"
print(label,tostring(value))
local where,after=text:find("\0",init,true)
print(where,after,where or 0)
local x,y=text:find("",init,true)
print(x,y)
