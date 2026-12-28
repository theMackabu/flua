local n=math.tointeger(arg[1]) or 600
local count=0
local mt={__add=function(v,w)
    count=count+1
    return setmetatable({x=v.x+w.x},{})
end}
local v=setmetatable({x=2},mt)
local s=0
for i=1,n do
    local tmp=v+{x=i}
    s=s+tmp.x
end
print(count,s)
local r={value=0}
local function write(t,x)
    rawset(t,"value",t.value+x)
    return t.value
end
for i=1,n do s=s+write(r,i) end
print(r.value,s)
local buffer={}
local function size(t) return #t end
for i=1,n do buffer[i]=size(buffer) end
print(buffer[1],buffer[2],buffer[n])
local function publish(dst,p)
    dst.last=p
    return p.value
end
local dst={}
for i=1,n do s=s+publish(dst,{value=i}) end
print(s,dst.last.value)
local hits=0
local function fresh(i)
    local a=setmetatable({value=i},{__gc=function() hits=hits+1 end})
    return a.value
end
for i=1,n do s=s+fresh(i) end
collectgarbage()
print(s,hits)
