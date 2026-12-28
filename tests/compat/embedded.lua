local function make(name, env)
    return assert(load("return function(x) return x+offset end",name,"t",env))()
end
local a=make("=A",{offset=10})
local b=make("=B",{offset=20})
print(a~=b, a(1), b(1), debug.getinfo(a,"S").source, debug.getinfo(b,"S").source)
local f=assert(load([[return assert(load("return 9*9"))()]]))
print(f())
local bad,msg=load("return 3", "wrong mode", "b")
print(bad,msg)
local fail,why=load("return !")
print(fail, type(why))
local done=false
local callback=assert(load(function()
    if not done then done=true;return "return 30" end
end))
print(callback())
for i=1,20 do
    local c=make("=inst"..i,{offset=i})
    collectgarbage()
    assert(c(i)==i+i)
end
print(a(3),b(3))
