local values = {}
local invalid = 0
for i = 1, #arg do
    local n = math.tointeger(arg[i])
    if n then
        values[#values + 1] = n
    else
        invalid = invalid + 1
    end
end
local sum = 0
for _, value in ipairs(values) do sum = sum + value end
print("valid", #values, "invalid", invalid, "sum", sum)
