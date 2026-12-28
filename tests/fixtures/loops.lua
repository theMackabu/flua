local function fib(n)
    local a, b = 0, 1
    for i = 1, n do
        a, b = b, a + b
    end
    return a
end
print(fib(40))

local total = 0
for i = 10, 1, -2 do
    total = total + i
end
while total > 20 do
    total = total - 1
    if total == 23 then break end
end
print(total)
