local list={7,nil,11,13}
for k,v in pairs(list) do print("pairs",k,v) end
for k,v in next,table.pack(1,nil,3) do print("pack",k,v) end
print(next({}),next({answer=42}))
local f,s,k,c=pairs({1,2})
print(f==next,k,c,f(s))
local t={5,6,7}
for i,v in pairs(t) do t[i]=nil; print("remove",i,v) end
print(next(t))
local cl={}
local function iter(n,i)
    if i<n then return i+1,i*i end
end
for i,x,z in iter,4,0 do cl[i]=function() return i,x,z end end
print(cl[1](),cl[2](),cl[3](),cl[4]())
local function countdown(start)
    return function()
        if start>0 then start=start-1;return start end
    end
end
for x in countdown(4) do print("count",x) end
local calls=0
local function falsefirst(_,previous)
    if previous==nil then return false,17 end
    if previous==false then return 0,18 end
end
local function source(tag)
    return setmetatable({tag=tag},{
        __pairs=function(t)
            local done=setmetatable({},{__close=function(_,err)
                calls=calls+1; print("closed",t.tag,err)
            end})
            return falsefirst,t,nil,done
        end
    })
end
for k,v in pairs(source("normal")) do print("iter",k,v) end
for k,v in pairs(source("break")) do print("iter",k,v); break end
print(pcall(function()
    for k,v in pairs(source("error")) do error("test",0) end
end))
print("closed count",calls)
local function yields(_,i)
    if i<2 then
        return i+1,coroutine.yield("next",i)
    end
end
local co=coroutine.create(function()
    for i,v in yields,nil,0 do print("reply",i,v) end
    return "end"
end)
print(coroutine.resume(co))
print(coroutine.resume(co,42))
print(coroutine.resume(co,false))
local values=coroutine.wrap(function()
    coroutine.yield("a",1)
    coroutine.yield("b",2)
end)
for k,v in values do print("wrap",k,v) end
local wait=coroutine.create(function()
    for k,v in pairs(source("suspended")) do coroutine.yield(k,v) end
end)
print(coroutine.resume(wait))
print("closing",coroutine.close(wait))
print("final",calls,coroutine.status(wait))
