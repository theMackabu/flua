local x, y = {}, {}
for i = 1, 100000 do
    x[i] = i % 100
    y[i] = (i + 7) % 100
end

local function dot(a, b)
    local total = 0
    for i = 1, #a do total = total + a[i] * b[i] end
    return total
end

print(dot(x, y))
