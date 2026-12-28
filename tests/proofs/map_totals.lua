local h={}
for w in (arg[1] or "ab a b a a abc"):gmatch("%a+") do
    h[w]=(h[w] or 0)+1
end
local ct,total,bytes,xor=0,0,0,0
for word,n in pairs(h) do
    ct=ct+1
    total=total+n
    bytes=bytes+#word*n
    xor=xor~n
end
print(ct,total,bytes,xor)
local distinct=0
for word in next,h do distinct=distinct+1 end
print(distinct)
