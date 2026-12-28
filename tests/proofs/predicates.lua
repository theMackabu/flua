local name=arg[1] or "untitled"
local n=tonumber(arg[2]) or 12
local same=name:lower()=="alpha"
local large=n>3
print(#name>1, name=="", same, not same, not not large)
print(n>=0,n<0,n~=12,n<=-1,n>9007199254740992.0)
print(type(large), tostring(same), large==same, large~=same)
print(arg[1]==arg[2],arg[1]==nil,arg[1]=="",not arg[4])
if same then print("alpha",#name) else print("other",#name) end
if n>=3.75 then print("high") end
local list={"a","b","c"}
print(list[1]==name,list[1]<name, ("["..name.."]")=="[a]")
