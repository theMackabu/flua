local values = {}
for line in io.lines() do
    local n = tonumber(line, 10)
    if n then values[#values+1] = n end
end
local rises = 0
for i=2,#values do
    if values[i] > values[i-1] then rises = rises + 1 end
end
print(#values, rises)
