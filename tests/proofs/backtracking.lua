local s=arg[1] or "aaaaaabaaaab12 x123456789x "
for a,b in s:gmatch("(a+)(a)") do print(a,b) end
for pos,v,last in s:gmatch("()(.-)b()") do print(pos,v,last) end
for pos,v,last in s:gmatch("()(.*)b()") do print(pos,v,last) end
for a,b,c in s:gmatch("(%d*)(%d?)(%d+)") do print(a,b,c) end
for v,t in s:gmatch("([a-b]*)a(a+b)") do print(v,t) end
