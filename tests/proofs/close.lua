local trace=""
local mt={__close=function(t,e)
    assert(e==nil)
    trace=trace..t.name
end}
local function resource(name) return setmetatable({name=name},mt) end
local function f(x)
    local a <close> = resource("a")
    do
        local b <close> = resource("b")
        local c <close> = resource("c")
        local nothing <close> = false
    end
    local d <close> = resource("d")
    return trace,x+1
end
print(f(41))
print(trace)
local recent
do
    local t=4
    recent=function() return t end
    local a <close> = setmetatable({}, {__close=function()
        t=t+12
    end})
end
print(recent())
do
    local t <close> = resource("e")
    mt.__close=function(o) trace=trace.."!"..o.name end
end
print(trace)
