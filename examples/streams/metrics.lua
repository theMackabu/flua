local totals = {}
local rows, rejected, sum = 0, 0, 0
for line in io.lines() do
    local key, digits = line:match("^([%a_][%w_]*)=(%d+)$")
    if key then
        local value = tonumber(digits, 10)
        totals[key] = (totals[key] or 0) + value
        sum = sum + value
        rows = rows + 1
    else
        rejected = rejected + 1
    end
end
local key = arg[1] or "api"
print("rows", rows, "rejected", rejected, "sum", sum)
print(key, totals[key] or 0)
