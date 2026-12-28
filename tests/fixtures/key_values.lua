local text = arg[1] or "size=2048; attempts=03; retry_ms=150"
local total, count = 0, 0
for key, digits in text:gmatch("([%a_][%w_]*)%s*=%s*(%d+)") do
    local value = tonumber(digits, 10)
    print(key, value)
    total, count = total + value, count + 1
end
print(count, total)
