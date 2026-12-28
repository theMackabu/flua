local function norm(x,y)
    return math.sqrt(x*x+y*y)
end
print(norm(3,4),math.fmod(-7,3),math.fmod(-7.0,3),math.fmod(math.mininteger,-1))
print(math.sin(0),math.cos(0),math.tan(0),math.exp(0))
print(math.asin(0),math.acos(1),math.atan(0),math.atan(0,2))
print(math.log(1),math.log(32,2),math.log(100,10),math.log(3,3))
local sum=0.0
for i=1,100 do
    local x=i/4
    sum=sum + math.sqrt(x*x)+math.fmod(x,4)
end
print(sum,math.rad(180),math.deg(math.pi))
local function work(k,n)
    local s=0.0
    for i=1,n,k do s=s+i end
    return s
end
print(work(0.125,2),work(-0.5,-3))
