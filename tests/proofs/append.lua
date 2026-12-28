local n=math.tointeger(arg[1]) or 1035
local a,b,c={},{},{}
local alias=a
for i=1,n do
    if i%3==0 then table.insert(a,i*i) end
    if i%5==0 then alias[#a+1]=i end
    table.insert(b,#a*0.25)
    c[#c+1]=i%2==0
end
local s=0
for i,v in ipairs(a) do s=s+v*i end
local f,flags=0.0,0
for i=1,#b do f=f+b[i] end
for _,v in ipairs(c) do if v then flags=flags+1 end end
print(#alias,#b,#c,s,f,flags)
local t={}
for row in ("a1 12,x5 333; 888\nend"):gmatch("[^;]+") do
    for digit in row:gmatch("%d") do
        if digit~="8" then table.insert(t,tonumber(digit)) end
    end
end
print(#t,table.concat(t,","))
