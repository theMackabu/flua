local n=tonumber(arg[1]) or 2500000
local t=0
for i=1,n do
    if i%17==0 then t=t-i else t=t+i*i end
end
print(t)
local x,y=0,1
for i=1,n do
    x,y=y,x+y
end
print(x,y)
local z=0.0
for i=1,n do z=z+i*0.5 end
print(z)
