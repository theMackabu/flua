local shifts = {math.mininteger, -1000, -65, -64, -63, -32, -1, 0, 1,
                31, 32, 63, 64, 65, 1000, math.maxinteger}
for i=1,#shifts do
    local n=shifts[i]
    local v=0x9182736455aa44ff
    print(n, v << n, v >> n, 1 << n, n >> 3, n << 5, -7 >> n)
    print(n & 0xff, n ~ 0x77, n | 42, ~n, (n ~ v) & ~v, n | v)
    print(math.abs(n),math.min(n,-1),math.max(5,n,0))
end
local sum=0.0
for i=-9,9 do
    local value=i / 4
    sum=sum + value ^ 2
    print(value, math.sqrt(i*i), math.type(value), math.type(i), math.type("1"))
    print(value // 1.5, value % 1.5, i % -2.0, i // -2.0, i//-2, i%-2)
end
print(sum, math.maxinteger, math.mininteger, math.min(-0.0,0.0),math.max(2,2.0))
