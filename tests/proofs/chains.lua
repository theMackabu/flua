local trace=""
local function render(x)
    if type(x)=="table" then return x.value end
    return tostring(x)
end
local concat={__concat=function(a,b)
    trace=trace.."("..type(a)..","..type(b)..")"
    return "["..render(a)..":"..render(b).."]"
end}
local x=setmetatable({value="left"},concat)
local y=setmetatable({value="right"},concat)
local s=arg[1] or "abc"
print("prefix"..x .. 23 .. y..s.."!")
print(x..y..x, s..x..s..y, x..2)
print(trace)

local nextcall=setmetatable({scale=4},{
    __call=function(t,obj,k)
        return obj.offset+t.scale*k,t==obj
    end
})
local callable=setmetatable({offset=2},{__call=nextcall})
print(callable(10))
local plus=setmetatable({offset=7},{__call=function(self,l,r)
    return l.x+r.x+self.offset
end})
local a=setmetatable({x=9},{__add=plus})
print(a+{x=26})
local raw=setmetatable({x=1},{__index=rawget,__newindex=rawset})
raw.answer=42
print(raw.missing,raw.x,raw.answer)
local mt={__lt=function(a,b)return a.x<b.x end,
          __le=function(a,b)return a.x<=b.x end,
          __eq=function(a,b)return a.x==b.x end}
local n=math.tointeger(arg[2]) or 10
local left=setmetatable({x=n},mt)
local right=setmetatable({x=7},mt)
print(left==right,left~=right,left<right,left<=right,left>right,left>=right)
if left<right then print("left") else print("right") end
