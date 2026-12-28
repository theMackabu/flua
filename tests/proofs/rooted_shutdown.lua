local total=0
local mt={__gc=function(o)
    total=total+o.value
    print("release",o.name,total)
end}
local strong={}
local first=setmetatable({name="first",value=3},mt)
strong[1]=first
first=nil
local second=setmetatable({name="second",value=4},mt)
collectgarbage("collect")
print(total,collectgarbage("isrunning"))
second.value=second.value+strong[1].value
print(second.value)
