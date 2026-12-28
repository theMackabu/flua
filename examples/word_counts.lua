local text = arg[1] or "Red blue red, green blue, RED"
local counts = {}
local distinct, total = 0, 0
for match in text:gmatch("[%a_]+") do
    local word = match:lower()
    local seen = counts[word] or 0
    if seen == 0 then distinct = distinct + 1 end
    counts[word] = seen + 1
    total = total + 1
end
local wanted = arg[2] or "red"
print(wanted, counts[wanted] or 0)
print(distinct, total)
