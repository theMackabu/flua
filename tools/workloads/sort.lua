local count = math.min(math.tointeger(arg[1]) or 50000, 1000000)
local seed = math.tointeger(arg[2]) or 13
local original = {}
for i = 1, count do
    seed = (seed * 48271) % 2147483647
    original[i] = seed - 1073741823
end
local descending = table.move(original, 1, #original, 1, {})
table.sort(original)
table.sort(descending, function(a, b) return a > b end)

local checksum, mismatches = 0, 0
for i = 1, #original do
    if original[i] ~= descending[#descending - i + 1] then
        mismatches = mismatches + 1
    end
    checksum = checksum + i * original[i]
end
print(#original, checksum, mismatches)
