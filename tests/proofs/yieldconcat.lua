local hits=0
local mt={__concat=function(a,b)
    hits=hits+1
    local x=coroutine.yield("concat",hits,type(a),type(b))
    return x
end}
local a=setmetatable({},mt)
local b=setmetatable({},mt)
local co=coroutine.create(function()
    return "prefix:"..a.."middle"..b.."suffix"
end)
print(coroutine.resume(co))
print(coroutine.resume(co,a))
print(coroutine.resume(co,"ok"))
print(coroutine.resume(co,"end"))
print(hits,coroutine.status(co))
