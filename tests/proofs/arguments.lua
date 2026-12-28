local count=tonumber(arg[1]) or 25
local scale=math.tointeger(arg[2]) or 3
local s=0
for i=1,count do s=s+i*scale end
local t=0
for i=-1,count,-1 do t=t+i end
print(count,math.type(count),scale,s,t)
print(tonumber("101101",2),tonumber("  -a1 ",16),tonumber("zz",36))
print(tonumber("not numeric"),tonumber("2\0"),tonumber("0x1.fp+3"))
print(math.tointeger("3.00"),math.tointeger("3.75"),math.tointeger(true))
