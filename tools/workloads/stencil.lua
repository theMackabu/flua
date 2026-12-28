local n=math.tointeger(arg[1]) or 90000
local a,b={},{}
for i=1,n do
    a[i]=i%127
    b[i]=0
end
for t=1,28 do
    for i=2,#a-1 do
        b[i]=(a[i-1]+2*a[i]+a[i+1])>>2
    end
    for i=1,#b do a[i]=b[#b-i+1] end
end
local sum=0
for i,v in ipairs(a) do sum=sum+i*v end
print(sum)
