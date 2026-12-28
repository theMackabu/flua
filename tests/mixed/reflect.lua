local function make(factor)
    return function(x, y) return factor*x+y end
end
local fn=make(2)
local other=make(11)
print(fn(3,4))
local name, factor=debug.getupvalue(fn,1)
print(name,factor)
debug.setupvalue(fn,1,1.5)
print(fn(3,4))
debug.upvaluejoin(fn,1,other,1)
print(fn(3,4))
local mt={__mul=function() return 100 end}
debug.setupvalue(other,1,setmetatable({},mt))
print(fn(3,4))
debug.setupvalue(fn,1,2)
print(other(6,1))

local seen=false
local function combine(a,b)
    local sum=a+b
    return sum*3
end
local function hook(event)
    if not seen and event=="line" and debug.getinfo(2,"f").func==combine then
        local key,x=debug.getlocal(2,1)
        assert(key=="a" and x==4)
        seen=true
        assert(debug.setlocal(2,1,10)=="a")
    end
end
print(combine(4,2))
debug.sethook(hook,"l")
local hooked=combine(4,2)
debug.sethook()
print(hooked,seen,combine(4,2))
local info=debug.getinfo(combine,"uS")
print(info.nparams,info.isvararg,info.what)
