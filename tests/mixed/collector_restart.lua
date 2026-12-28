local trace=""
local function set(name)
    local o=setmetatable({name=name},{__gc=function(v) trace=trace..v.name end})
    return o
end
local weak=setmetatable({},{__mode="v"})
collectgarbage("stop")
do
    local x=set("x")
    weak[1]=x
end
print(weak[1].name,trace,collectgarbage("isrunning"))
collectgarbage("restart")
collectgarbage()
collectgarbage()
print(trace,weak[1]==nil)
local key=setmetatable({},{__mode="k"})
do local t={};key[t]={t} end
collectgarbage()
collectgarbage()
print(next(key)==nil)
local w=setmetatable({},{__mode="v"})
local anchor={value=42}
w[1]=anchor
collectgarbage()
print(w[1]==anchor,w[1].value)
anchor=nil
collectgarbage()
print(w[1]==nil)
