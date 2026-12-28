local function length_sum(n)
    local total = 0.0
    for i = 1, n do
        local x = (i % 32) - 16
        total = total + math.sqrt(x*x + 2.0) + math.abs(x)
    end
    return total
end
local n=tonumber(arg[1]) or 1000000
assert(collectgarbage("count") > 0)
print(string.format("%.6f", length_sum(n)))
