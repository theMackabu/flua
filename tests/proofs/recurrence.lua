local function choose(n,k)
    if n<=1 then return 1 end
    if k==0 then return 1 end
    if k==n then return 1 end
    return choose(n-1,k-1)+choose(n-1,k)
end
print(choose(12,6),choose(16,2))
local offset=0.125
local function weighted(x,n)
    if n<1 then return x end
    return weighted(x*0.5+offset,n-1)+x
end
print(weighted(11.5,16))
offset=-0.25
print(weighted(3.25,128),weighted(8.5,0x8000000000000000))
local function split(n,seed)
    if n<0 then return seed end
    if n%2==0 then return split(n-2,seed+1) end
    return split(n-1,seed)+n
end
print(split(61,3),split(0,7))
