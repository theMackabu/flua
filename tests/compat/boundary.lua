local function add(a,b) return a+b end
local function native(f,n,x)
    if n==0 then return x,"done" end
    return f(native,n-1,x+1)
end
local make = assert(load([[
    return function(nat,n,x)
        if n==0 then return x,"done" end
        return nat(dynamic, n-1, x+1)
    end
]], "=tail", "t", _ENV))
dynamic=make()
print(native(dynamic,50000,10))
print(dynamic(native,50000,11))

local k=0
local f=assert(load("local x,y=...; return bridge(x,y), x-y", "=sum", "t", {
    bridge=function(x,y) k=k+1; return add(x,y) end
}))
print(f(4,7))
print(k)
local dumped=string.dump(add,true)
local loaded=assert(load(dumped,"=binary","b"))
print(loaded(50,9))
print(load(dumped, "bad", "t") == nil)
local ok,msg=pcall(assert(load("return (...)(3)", "=try")),function(x) error(x+39,0) end)
print(ok,msg)
local code={"return ","..."," * 4"}
local i=0
local reader=assert(load(function() i=i+1; return code[i] end))
print(reader(4))
print(load("not valid lua") == nil)
collectgarbage("collect")
print(f(12,3))
