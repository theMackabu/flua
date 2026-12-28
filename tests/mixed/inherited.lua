local function weight(t,i) return (t.scale+t[1])*t[i]+t.shift end
local function sum(t,n)
    local total=0
    for i=1,n do total=total+t[i]*t.scale end
    return total
end
local function update(t,n)
    for i=1,n do t.counter=t.counter+i end
end
local p={scale=3,shift=-1,11,22,33,44}
local inner=setmetatable({[2]=5},{__index=p})
local t=setmetatable({},{__index=inner})
assert(collectgarbage("count")>0)
print(weight(t,2),sum(t,4))
p.scale=4
t[3]=7
print(weight(t,3),sum(t,4))
local hits=0
setmetatable(inner,{__index=function(_,k) hits=hits+1;return p[k] end})
print(weight(t,2),sum(t,4),hits)

local a={1,2,3,scale=5}
setmetatable(a,{__index=function(_,key) hits=hits+1;return key*7 end})
print(sum(a,4),hits)
local chain={}
chain.__index=chain
setmetatable(chain,chain)
print(pcall(function() return weight(chain,1) end)==false)

local count=0
local store=setmetatable({},{
    __index={counter=10},
    __newindex=function(self,key,value)
        count=count+1
        rawset(self,key,value+30)
    end
})
update(store,10)
print(store.counter,count)
update(store,5)
print(store.counter,count)
