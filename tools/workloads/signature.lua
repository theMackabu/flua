local function multiply_add(x,y,z,n)
    local total=0.0
    for i=1,n do
        total=total+(i*x*y+z)
    end
    return total
end
local n=tonumber(arg[1]) or 2000000
assert(collectgarbage("count")>0)
print(multiply_add(0.125,2.5,7.0,n))
