local d=require "debug"
local function make(seed)
    local value=seed
    local function inc(delta) value=value+delta;return value end
    local function get() return value end
    return inc,get
end
local inc,x=make(3)
local other,y=make(80)
print(d.getupvalue(inc,1))
print(inc(2),x(),d.setupvalue(inc,1,10),x())
print(d.upvalueid(inc,1)==d.upvalueid(x,1),d.upvalueid(inc,1)==d.upvalueid(y,1))
print(type(d.upvalueid(x,1)),d.upvalueid(x,7))
d.upvaluejoin(inc,1,y,1)
print(d.upvalueid(inc,1)==d.upvalueid(y,1),inc(3),y(),x())
print(other(1),inc(1),y())
print(d.getlocal(inc,1),d.getlocal(inc,12))
print(select("#",d.getupvalue(x,7)),select("#",d.setupvalue(x,2,7)))
local info=d.getinfo(inc,"uSflnrtL")
print(info.what,info.linedefined,info.lastlinedefined,info.nparams,info.nups,info.isvararg)
print(info.func==inc,info.name,info.namewhat,info.currentline,info.ntransfer,info.extraargs)
print(info.activelines[4],info.activelines[17],d.gethook())
local mt={__metatable="hidden"}
local p=setmetatable({},mt)
print(d.getmetatable(p)==mt,getmetatable(p))
d.setmetatable(p,nil)
print(getmetatable(p))
local function run(a, ...rest)
    return a,rest.n
end
local r=d.getinfo(run)
print(r.isvararg,r.nparams,r.istailcall)
