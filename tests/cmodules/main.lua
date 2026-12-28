local probe,origin=require "probe"
local calc=require "native.calc"
print(origin,probe.scale(7),calc.twice(21))
local task=coroutine.create(function() return probe.pause() end)
print(coroutine.resume(task))
print(coroutine.resume(task,32))
do local ref=probe.object(); assert(type(ref)=="userdata") end
collectgarbage()
collectgarbage()
print(probe.count(),probe.late())
print(calc.apply(function(a) return a,a+1 end,21))
