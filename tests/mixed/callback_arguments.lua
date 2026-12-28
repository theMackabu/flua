local function lookup(t,key) return t.x*2 end
local function callback(_,value) return value*3 end
local function alternative(_,value,unused)
    if value<0 then return -value end
    return value+1
end
local function both(t,key) return t.x+#key end
local function through(t,k) return t[k] end
local function conditional(a,b)
    if a<=0 then return b end
    return a+1
end
local t=setmetatable({x=5},{__index=lookup})
assert(collectgarbage("count")>0)
print(t.thing,t[{}],t[false],callback(nil,5),alternative({},9,{}),alternative(nil,-7))
print(both(t,"abc"),through(t,"x"),conditional(0,"visible"))
local hits=0
local x=setmetatable({}, {__mul=function(_,n) hits=hits+1;return n*4 end})
print(callback({},x),hits)
t.x=x
print(t.another,hits)
local calls=0
debug.sethook(function() calls=calls+1 end,"c")
local result=callback("hello",100)
debug.sethook()
print(result,calls>0)
