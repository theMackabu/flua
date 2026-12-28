local function kernel(limit, scale)
    local total = 0
    for i = 1, limit do
        if i % 2 == 0 then total = total + i * scale
        else total = total - i end
    end
    return total
end

local function add(a, b) return a+b end
local function dot(a,b) return a.x*b.x + a.y*b.y end
local function affine(a,b) return a * 31 + b end
local function sequence(a,b) return a+b, a-b end

local a,b = {x=2,y=3},{x=4,y=5}
local function run(kind,n)
  local s=0
  if kind=="kernel" then
    s=kernel(n,3)
  elseif kind=="add" then
    for i=1,n do s=add(i,s) end
  elseif kind=="dot" then
    for i=1,n do s=s+dot(a,b) end
  elseif kind=="affine" then
    for i=1,n do s=affine(i,s) end
  elseif kind=="pair" then
    for i=1,n do local x,y=sequence(i,s); s=x+y end
  end
  return s
end
for i=1,3 do print(run(arg[1],tonumber(arg[2]))) end
