local function apply(x, y, z, n)
    local total=0.0
    for i=1,n do total=total+(i*x*y+z) end
    return total
end
local function expose(x,y,z,n)
    local s=x*y+z
    return s,y,n
end
local function carry(x,y,z,n)
    local total=0.0
    for i=1,n do total=y;z=z+1.0 end
    return total
end
local function raw(x,y,z,n)
    local s=x*y
    return s+z+n,s
end
local function report(...)
    local a,b,c=...
    print(a,b,c,math.type(a),math.type(b),math.type(c))
end
assert(collectgarbage("count")>0)
report(apply(0.125,1.5,7.0,18))
report(apply(0.125,2,7,19))
report(apply(0.125,math.maxinteger,math.mininteger,3))
report(apply(math.maxinteger,0.25,1.5,3))
report(expose(2.5,2.5,3.5,2))
report(expose(2.5,2,3.5,2))
report(carry(2.5,2.5,3.5,2))
report(carry(2.5,2,3.5,2))
report(raw(1.0,2.0,3.0,4.0))
report(raw(math.maxinteger,2,1.0,2.0))
