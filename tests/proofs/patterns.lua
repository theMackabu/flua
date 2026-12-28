local text=(arg[1] or "xy=01;x=78; numbers=999;zz=5;ab=30")
local sum=0
for pos,key,value,last in text:gmatch("()([%a_][%w_]*)=(%d%d)()") do
    sum=sum+tonumber(value)
    print(pos,key,value,last,key:byte(-1),key:byte(#key),value:byte(1,2))
end
print(sum)
for a,b,c in text:gmatch("((%a+)=)(%d+)") do print(a,b,c) end
for a,b in text:gmatch("([%a_]*)=(%d+)") do print(#a,b) end
local bytes="ignored =xyz =33 \0bad=abc k_9 = aa77; final=0a"
for pos,name,hex,after in bytes:gmatch("()([%a_][%w_]*)%s*=%s*(%x+)()") do
    print(pos,name,hex,tonumber(hex,16),after)
end
for a,b,c in ("a:=b; :h; q:"):gmatch("(%a*):(%=?)(%a*)") do
    print(#a,#b,#c,a..b..c)
end
for a,b in ("aaa"):gmatch("(())a") do print(#a,b) end
for first,last in ("ABCD-AZ--BC"):gmatch("([A-Z][A-Z])()") do
    print(last,first:byte(-2,-1))
end
local data=("latency=13,count=8,read=1200;"):rep(290)
local total=0
for key,value in data:gmatch("(%a+)=(%d+)") do
    total=total+tonumber(value)+#key
end
print(total)
for value in ("0 11 0123 FFFFFfffffffFFFFf"):gmatch("%x+") do
    print(tonumber(value,16))
end
