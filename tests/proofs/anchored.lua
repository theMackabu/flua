local data=arg[1] or "abc=42"
print("match",data:match("^([a-z]+)=(%d+)$"))
print("find",data:find("()(%d+)()$"))
print("none",data:match("^(%s+):([a-z]+)$"))
print(select("#",data:find("()(%d+)()$")),select("#","prefix",data:find("(%x+)%s+$")))
print(data:gsub("^([a-z]+)=(%d+)$","%2 %1"))
print(data:gsub("(.)(.-)$","%1:%2"))
local a,b=data:upper():match("(%a+)=(%d+)$")
if a then
    local total=0
    for digit in b:gmatch("%d") do total=total+tonumber(digit) end
    print(a,b,total)
end
print(a or "missing",b or "?",tostring(a))
for s in data:gmatch("%d+$") do print("suffix",s) end
print(("abc$"):find("c%$"))
