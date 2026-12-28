local n = math.tointeger(arg[1]) or 1000000
local remaining = {}
for i = 1, n do remaining[i] = true end

local count, sum = 0, 0
for p = 2, n do
    if remaining[p] then
        count = count + 1
        sum = sum + p
        for multiple = p, n, p do
            remaining[multiple] = false
        end
    end
end
print(count, sum)
