local n=math.tointeger(arg[1]) or 1000000
local a,b=0,1
while a<n do
    if a%3==1 then b=b+a else b=b-2 end
    a=a+1
end
print(a,b)
local z=0
repeat
    z=z+1
    a=a-1
until a<5
print(z,a)
local i=0
::begin::
i=i+1
b=b~(i*47)
if i<n then goto begin end
print(i,b)
