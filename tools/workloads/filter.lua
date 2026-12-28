local values = {}
for i=1,math.tointeger(arg[1]) or 800000 do
    if i%7==3 then values[#values+1]=i*3 end
    if i%11==4 then table.insert(values,i+17) end
end
local s=0
for i,x in ipairs(values) do s=s+i*x end
print(#values,s)
