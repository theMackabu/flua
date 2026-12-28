local n=math.tointeger(arg[1]) or 401
local seed={x=2}
local current=seed
local identities={[seed]="same"}
for i=1,n do current={x=current.x+1} end
print(rawequal(seed,current),current==seed,identities[current])
current.x=current.x+8
print(seed.x,current.x)

local function run(n)
    local a={x=1}
    local b=a
    for i=1,n do
        if rawequal(a,b) then b.x=b.x+3 end
        a={x=a.x+1}
    end
    return a.x,b.x
end
print(run(n))
local p={x=1}
local expose={}
local function step(t,i)
    local next={x=t.x+i}
    expose.current=next
    return next
end
for i=1,n do p=step(p,i) end
print(p==expose.current,p.x)
local first,last={name="first"},{name="last"}
local q=setmetatable({x=1},first)
for i=1,n do q=setmetatable({x=q.x+1},last) end
print(q.x,getmetatable(q).name)
