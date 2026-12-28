local function read(s, i)
    return s:byte(i) + s:len()
end
local function select_value(t, i)
    if i < 2 then return t[1], 1 end
    return t[i] + 1, 2
end
local function process(s, t, n)
    local sum = 0
    for i = 1, n do
        local x = read(s, i)
        local y, weight = select_value(t, i)
        sum = sum + x + y * weight
    end
    return sum
end
local values = {1, 2, 3, 4}
print(process("A\0BD", values, 4))
print(process("", values, 0))
print((pcall(process, "ABC", values, 4)))
local calls = 0
values[4] = nil
setmetatable(values, {__index=function(_, i)
    calls = calls + 1
    return i * 10
end})
print(process("ABCD", values, 4), calls)
values[4] = 4
local byte = string.byte
string.byte = function() calls = calls + 1; return 11 end
print(process("ABCD", values, 4), calls)
string.byte = byte
local original = read
read = function(s, i) return i * 3 end
print(process("ABCD", values, 4))
read = original
print(process("ABCD", values, 4))
