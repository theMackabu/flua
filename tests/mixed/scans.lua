local value=arg[1] or "a,b,ccc,d"
local iter=value:gmatch("([^,]+)")
local held
for word in iter do
    held=word
    if word=="b" then break end
end
collectgarbage()
print(held,iter())
local saved={}
for k in value:gmatch("(%w+)") do saved[#saved+1]=k end
print(table.concat(saved,":"))
for token in value:gmatch("%b()") do print(token) end
local matches=0
for pos,entry in value:gmatch("()(%w*)") do matches=matches+#entry+pos end
print(matches)
local function failed()
    for token in value:gmatch("[") do print(token) end
end
print((pcall(failed)))
