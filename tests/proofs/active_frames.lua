local function inspect(n)
    local current=debug.getinfo(1)
    local parent=debug.getinfo(2,"Sutnlf")
    print(current.name,current.namewhat,current.istailcall,current.what,current.currentline)
    print(current.func==inspect,current.nparams,current.isvararg,current.extraargs)
    print(parent.name,parent.namewhat,parent.istailcall,parent.what,parent.currentline)
    local name,x=debug.getlocal(2,1)
    print(name,x)
    print(debug.setlocal(2,1,x+n))
    print(debug.getlocal(2,1))
    print(debug.getlocal(1,700))
end

local function outer(value,...)
    local function get() return value end
    print(debug.getlocal(1,-1))
    print(debug.getlocal(1,-2))
    print(debug.getlocal(1,-3))
    inspect(5)
    print(value,get())
    print(debug.setlocal(1,1,17))
    return get()
end
print(outer(11,12,"extra"))

local function leaf(x)
    local a=debug.getinfo(1)
    local b=debug.getinfo(2)
    print(a.name,a.namewhat,a.istailcall,b.what,b.currentline)
    return x*2
end
local function tail(x) return leaf(x+1) end
print(tail(5))
local methods={}
function methods:test()
    local i=debug.getinfo(1,"n")
    print(i.name,i.namewhat)
end
methods:test()
local info=debug.getinfo(1,"lSnt")
print(info.currentline,info.what,info.name,info.namewhat,info.istailcall)
local here=debug.getinfo(0)
print(here.source,here.short_src,here.name,here.namewhat,here.func==debug.getinfo)
local builtin=debug.getinfo(print)
print(builtin.what,builtin.source,builtin.nups,builtin.isvararg,builtin.func==print)
local main=coroutine.running()
print(debug.getinfo(main,1,"Sf").what)
