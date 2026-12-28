local t=setmetatable({},{__mode="k"})
t[{}]=true
collectgarbage()
print(next(t))

local w=setmetatable({},{__mode="v"})
w.k={}
collectgarbage()
print(w.k)
local anchor={x=42}
w.k=anchor
collectgarbage()
print(w.k.x,w.k==anchor)
anchor=nil
collectgarbage()
print(w.k)

local final, resurrected = 0, nil
local mt={__gc=function(obj)
    final=final+obj.x
    resurrected=obj
    print("collected",obj.x,w.k==nil)
end}
local child=setmetatable({x=37},mt)
w.k=child
collectgarbage()
print(w.k==child,final)
child=nil
collectgarbage()
print(resurrected.x,final,w.k)
resurrected=nil
collectgarbage()
print(final,collectgarbage("isrunning"))

collectgarbage("stop")
local last=setmetatable({},{__gc=function() print("finish") end})
collectgarbage()
print("body",last~=nil)
