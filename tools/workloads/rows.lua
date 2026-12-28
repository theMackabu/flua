local n = math.tointeger(arg[1]) or 50000
local label = arg[2] or "item"
local sum = 0
for i = 1,n do
    local row = ("%s:%06d/%04x"):format(label, i, i ~ 0xab)
    for j = 1,#row do sum = (sum + row:byte(j)) & 0xffffffff end
end
print(sum)
