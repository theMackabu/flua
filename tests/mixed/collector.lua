print(collectgarbage("isrunning"),collectgarbage("generational"))
print(collectgarbage("stop"),collectgarbage(),collectgarbage("isrunning"))
print(collectgarbage("incremental"),collectgarbage("restart"),collectgarbage("isrunning"))
print(collectgarbage("generational"))
local trace=""
local mt={__gc=function(t) trace=trace..t.key end}
local weak=setmetatable({},{__mode="v"})
do
    local child=setmetatable({key="x"},mt)
    weak[1]=child
end
collectgarbage("collect")
collectgarbage("collect")
print(weak[1]==nil,trace)
local function boom()
    local guard <close> = setmetatable({}, {__close=function(t,e)
        print("closed with",e)
    end})
    error("failure",0)
end
print(pcall(boom))
local task=coroutine.create(function()
    print(coroutine.isyieldable())
    local proxy=setmetatable({}, {__tostring=function()
        return tostring(coroutine.isyieldable())
    end})
    return tostring(proxy)
end)
print(coroutine.resume(task))
