for _,name in ipairs{"minormul","majorminor","minormajor","pause","stepmul","stepsize"} do
    local original=collectgarbage("param",name,333)
    print(name,original>0,collectgarbage("param",name))
    print(collectgarbage("param",name,701),collectgarbage("param",name))
    collectgarbage("param",name,original)
end
local t=setmetatable({a="abc",b=1,c=false},{__mode="kv"})
t.a=(arg[1] or "default"):upper()
rawset(t,"x",true)
local key=setmetatable({name={v=9}},{__mode="k"})
local value=setmetatable({[{}]="text"},{__mode="v"})
collectgarbage("count")
collectgarbage("step",0)
collectgarbage()
print(t.a,t.b,t.c,t.x,key.name.v,getmetatable(value).__mode)
print(collectgarbage("stop"),collectgarbage("isrunning"))
local shared={}
local refs=setmetatable({},{__mode="kv"})
refs[shared]=t
print(refs[shared]==t)
local mt={__gc=function(o)
    print("final",o.name,t.a)
    t.a=o.name
end}
local a=setmetatable({name="a"},mt)
local b=setmetatable({name="b"},mt)
setmetatable(a,mt)
do
    local c=setmetatable({name="c"},mt)
    setmetatable(c,nil)
end
do
    local d=setmetatable({name="d"},mt)
    d.name="changed"
end
local e=setmetatable({name="e"},mt)
print("body",e.name,collectgarbage("isrunning"))
