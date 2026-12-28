local limit=tonumber(arg[1]) or 1100
local values={}
for i=1,limit do values[i]=i%5 end
local total=0
for i,v,unused in ipairs(values) do
    total=total+i*v
end
print(total,#values)
local length=0
for i,s in ipairs(arg) do
    length=length+#s
    print(i,s,#s,type(s))
end
print(length,#arg,select("#",...),select("#","fixed",...))
print(#tostring(arg[1]),#(arg[2] or ""))
