collectgarbage("stop")
local weak=setmetatable({},{__mode="v"})
local keys=setmetatable({},{__mode="k"})
local trace=""
local saved=nil
local mt={__gc=function(t)
    print("release",t.name,weak[t.name]==nil,keys[t])
    saved=t
    trace=trace..t.name
end}
do
    local t=setmetatable({name="x"},mt)
    local b=setmetatable({name="y"},mt)
    weak.x=t
    weak.y=b
    keys[t]=1
    keys[b]=2
    collectgarbage()
    print(weak.x.name,weak.y.name,trace)
end
collectgarbage()
print(weak.x==nil,weak.y==nil,trace,saved.name,keys[saved])
saved=nil
collectgarbage()
print(next(keys)==nil,trace)
print(collectgarbage("restart"),collectgarbage("isrunning"))
collectgarbage("stop")
local weakv=setmetatable({},{__mode="v"})
local function pin()
    local object={label="closure"}
    weakv[1]=object
    return function() return object end
end
local keep=pin()
collectgarbage()
print(weakv[1]==keep(),weakv[1].label)
keep=nil
collectgarbage()
print(weakv[1]==nil)

local map=setmetatable({},{__mode="k"})
local first={}
do
    local second,third={},{label="end"}
    map[second]=third
    map[first]=second
    weakv[1]=third
end
collectgarbage()
print(map[map[first]]==weakv[1],weakv[1].label)
first=nil
collectgarbage()
print(next(map)==nil,weakv[1]==nil)
do
    local cycle={}
    map[cycle]={back=cycle}
end
collectgarbage()
print(next(map)==nil)
local closure
do
    local inner={key=33}
    closure=function() return inner end
    weakv[1]=closure
    weakv[2]=inner
end
collectgarbage()
print(weakv[1]==closure,weakv[2].key)
closure=nil
print(collectgarbage("collect"),weakv[1]==nil,weakv[2]==nil)
