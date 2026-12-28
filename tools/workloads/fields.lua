local count = tonumber(arg[1]) or 2000000
local p = { x = 3, y = 5, subtotal = 0 }
local alias = p
for i = 1, count do
    p.x = (alias.x * 31 + i) & 0x7fffffff
    alias.y = (p.x ~ p.y) + 1
    p.subtotal = p.subtotal + alias.y
end
print(p.x, p.y, p.subtotal)
