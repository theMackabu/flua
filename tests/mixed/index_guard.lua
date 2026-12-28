local n=math.tointeger(arg[1]) or 10
local t={}
print("before")
for i=1,n do t[i]=i end
local s=0
for i=1,n-1 do s=s+t[i+1] end
print(s)
