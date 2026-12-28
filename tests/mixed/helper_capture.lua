assert(collectgarbage("count")>0)
local factor=3
local options={bias=7}
local function apply(x)
    return x*factor+options.bias
end
local function loop(n)
    local s=0
    for i=1,n do s=s+apply(i) end
    return s
end
print(loop(25))
factor=17
options.bias=42
print(loop(25))
factor="21"
print(loop(25))
factor=17
options.bias=nil
local hits=0
setmetatable(options,{__index=function()
    hits=hits+1
    return hits
end})
print(loop(25),hits)
options.bias=8
print(loop(25),hits)
local old=apply
apply=function(x) return x*x end
print(loop(25))
apply=old
debug.setupvalue(old,1,9)
print(loop(25))
local function dynamic(n)
    local a=11
    local function read(x) return a*x end
    local total=1
    local function peek() return total end
    if n>10 then debug.upvaluejoin(read,1,peek,1) end
    for j=1,n do total=total+read(j) end
    return total,peek()
end
print(dynamic(9),dynamic(14))
local function open(n)
    local scalar=11
    local function plus(i) return i+scalar end
    local total=0
    for i=1,n do total=total+plus(i) end
    return total
end
print(open(20))
local function reuse(t)
    local a=7
    local function at(i) return t[i]*a end
    local total=0
    for i=1,#t do total=total+at(i) end
    return total
end
print(reuse({3,4,5,6}))
