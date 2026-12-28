local function visit(t, n)
    local marker=type(n)
    local i,s=0,0
    while i<n do
        i=i+1
        s=s+t[i]
    end
    return s,marker
end
local list,misses={},0
for i=1,4096 do list[i]=i%11 end
print(visit(list,#list))
list[4090]=nil
setmetatable(list, {__index=function(_,i) misses=misses+1;return i%11 end})
print(visit(list,4096),misses)
local hooked=0
debug.sethook(function(event)
    if event=="line" and debug.getinfo(2,"f").func==visit then hooked=hooked+1 end
end,"l")
print(visit(list,15))
debug.sethook()
print(hooked)
local function steps(n)
    local label=type(n)
    local i,z=0,1
    repeat
        i=i+1
        z=(z*31+i)%65521
        if i>900 then break end
    until i>=n
    return i,z,label
end
print(steps(30))
print(steps(-1))
print(steps(10000))
local function fractions(n)
    local label=type(n)
    local x=0
    while x<n do x=x+1 end
    return x,label
end
print(fractions(6.25))
print(fractions(-1.0))
