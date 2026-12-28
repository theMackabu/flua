local total=0
for n,s in ipairs(arg) do
    local v=tonumber(s,10)
    local w=tonumber(s,16)
    print(n,#s,v,w)
    total=total+(v or 0)
end
for i=#arg,1,-2 do
    local v=arg[i]
    print(i,v:upper(),#v,math.tointeger(v))
end
for i=2,#arg do
    local raw=arg[i]
    local first=raw:byte()
    print(i,#raw,first)
end
for i=1,#arg+1 do
    print(type(arg[i]),math.tointeger(arg[i]))
end
print(total)
