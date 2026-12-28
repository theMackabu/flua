local function add(a, b)
    return a + b
end

local t = {name = "readings", 3, 8, 2.5}
local sum = 0
for i = 1, #t do
    sum = add(sum, t[i])
end
t.sum = sum
print(t.name .. ": " .. t.sum)
print(add(1, 2), add(1.5, 2.5), type(t.sum))
