local samples = {}
local rejected = 0
for line in io.lines() do
    local value = tonumber(line, 10)
    if value then
        samples[#samples + 1] = value
    else
        rejected = rejected + 1
    end
end
local sum, rises = 0, 0
for _, value in ipairs(samples) do sum = sum + value end
for i = 2, #samples do
    if samples[i] > samples[i - 1] then rises = rises + 1 end
end
print("accepted", #samples, "rejected", rejected, "sum", sum, "rises", rises)
