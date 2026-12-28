local x = arg[1] or "default"
local count = #arg
local n = 100
if count > 1 then
    n = count * 5
else
    n = n + count
end
if arg[1] then print("present", arg[1]) else print("absent") end
print(n, x, arg[3], type(arg[2]))
print("args", ...)
print(...)

local total = 13
for i = 1, #arg do
    print(i, arg[i])
    if i%2 == 0 then total=total+3 else total=total+1 end
end
for i = #arg, 1, -2 do total = total + i end
print(total)
