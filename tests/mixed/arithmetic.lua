local function bits(x,y)
    return (x & y) | (x ~ y), x << y, x >> y, ~x
end
local function floats(x,y)
    return x / y, x // y, x % y, x ^ 2
end
local function power(x,y)
    return x ^ y, x / y
end
for _,x in ipairs{math.mininteger, -73, -1, 0, 1, 901, math.maxinteger} do
    for _,y in ipairs{math.mininteger, -65, -64, -63, -1, 0, 1, 62, 63, 64, 65, math.maxinteger} do
        print(bits(x,y))
    end
end
for _,x in ipairs{-5, 0.0, 0.5, 7} do
    for _,y in ipairs{-3.25,-1,1,2,2.5} do print(floats(x,y)) end
end
print(power(4,-1),power(2,3),power(4,0.5))
print((pcall(bits,0.5,1)))
print(bits(3.0,-2.0))
local v=setmetatable({}, {__pow=function(a,b) return b+90 end,
    __div=function(a,b) return b-7 end})
print(power(v,2))
print((pcall(floats,2,0)))
print(floats(-5,3))
