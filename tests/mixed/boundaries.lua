local t={1,2,3}
local hits=0
setmetatable(t,{__len=function(x) hits=hits+1; return rawlen(x) end})
print(table.concat(t,"/"),hits)
local ok,message=pcall(table.insert,t,5,8)
print(ok,type(message))
local u=setmetatable({n=3,[1]="a"}, {__index=function(t,k) hits=hits+1;return "missing" end})
print(table.unpack(u,1,3))
print(hits)
local v=setmetatable({}, {__mode="v"})
local f=function() return type(v) end
print(f())
print((pcall(function() return string.format("%d",false) end)))
print(("alpha 45"):match("(%a+)%s+(%d+)"))
