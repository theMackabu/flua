assert(type(os.clock) == "function")
local function update(src, dst, n)
    for i = 2, n do
        dst[i] = src[i-1] * 2 + src[i] - src[i+1]
    end
    return dst[2], dst[n]
end
local a = {7, 11, 23, 31, 42}
print(update(a, {}, 4))
a[5] = 4.5
print(update(a, {}, 4))
a[5] = nil
local reads, writes = 0, 0
setmetatable(a, {__index=function(_, i)
    reads = reads + 1
    return i + 100
end})
local out = setmetatable({}, {__newindex=function(t, k, v)
    writes = writes + 1
    rawset(t, k, v)
end})
print(update(a, out, 4))
print(reads, writes)
local b = {math.maxinteger, -7, math.mininteger, 1, 0}
print(update(b, b, 4))
local sums = {}
local t = {[-1]=6, [0]=4, 1, 2, 3, 4, 5, [1000000]=9}
for i = -1, 4 do sums[i] = t[i]+t[i+1]+t[1000000] end
print(sums[-1], sums[0], sums[4])
