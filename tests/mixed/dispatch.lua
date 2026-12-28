local function add(a,b) return a+b end
local function read(a,b) return a.value+b.value end
local function index(a,b) return a[1]*b[2] end
local function pair(a,b) return a+b, a-b, a*b end
local function reduce(n,scale)
    local total=0
    for i=1,n do
        if i%2==0 then total=total+i*scale else total=total-i end
    end
    return total
end
local function tail(a,b) return pair(a,b) end
local function id(x) return x end

print(add(1,2),add(1.5,2),add(1,2.5),add(1.5,2.5),add("1",3))
print(pair(3,4))
print(tail(1.25,4))
local a,b,c,d=pair(1,2)
print(a,b,c,d)
print(id(pair(2,3)))
print(reduce(0,7),reduce(50,3),reduce(70,1.25))
print(reduce(6.75,3),reduce(-math.huge,3),reduce(0/0,3))
print(index({3},{2,7}),index({3.5},{2,4.5}))
print(read({value=7},{value=3}),read({value=0.5},{value=1.25}))

local calls=0
local mt={
    __add=function(x,y)
        calls=calls+1
        return read(x,y)
    end,
    __index=function(_,key)
        calls=calls+1
        return key=="value" and 19 or 5
    end
}
local obj=setmetatable({value=9},mt)
print(add(obj,{value=4}),calls)
obj.value=nil
print(read(obj,{value=4}),calls)
print(index(obj,{2,6}),calls)
obj.value=40
print(read(obj,{value=2}),calls)
mt.__add=function() return "changed" end
print(add(obj,obj),calls)
local ok, msg=pcall(add, false, 1)
print(ok, msg:match("boolean")~=nil)
print(add(6,7))
