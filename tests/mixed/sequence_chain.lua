local function sum(t,n)
    local total=0
    for i=1,n do total=total+t[i] end
    return total
end
local function pair(t,i) return t[1]+t[i] end
local function proxy(t) return setmetatable({},{__index=t}) end
local base={10,20,30,40,[-1]=3}
local chain=base
for i=1,15 do chain=proxy(chain) end
print(sum(chain,4))
print(sum(proxy(chain),4))
print(pair(chain,-1))

local middle=proxy(base)
local receiver=proxy(middle)
print(sum(receiver,4))
middle[2]=200
middle[-1]=77
print(sum(receiver,4),pair(receiver,-1))
local shadow=proxy(base)
shadow[-1]=8
print(pair(proxy(shadow),-1))
setmetatable(middle,{__index={1,2,3,4}})
print(sum(receiver,4))
local hits=0
setmetatable(middle,{__index=function(_,i) hits=hits+1; return base[i] end})
print(sum(receiver,4),hits)
base[4]=0.5
print(sum(proxy(base),4))
local cycle={}
setmetatable(cycle,{__index=cycle})
print(pcall(function() return sum(cycle,1) end)==false)
