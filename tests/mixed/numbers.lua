local function f(x,y) return x+y,x-y,x*y,x*5-y*7 end
local function g(x,y,z) return (x+y)*(z-x) end
local function s(a,b,z)
    local t=0
    for i=a,b,2 do
        if i%3==0 then t=t+i*z else t=t-i end
    end
    return t
end
local function compare(x,y)
    local c=x
    if x < y then c=x-y else c=y-x end
    return c+1
end
local function build(t)
    return function(x) return x*t.scale+t.bias end
end
local function read(a,b)
    return a.x+b.y,a.y+b.x
end
local function run()
    local a={scale=1,bias=2}
    local k=build(a)
    local numbers={0,-1,1,127,-127,0x7fffffffffffffff,0x8000000000000000,2^53,9007199254740993,1.5,-4.25,-0.0,0.0,1/3}
    for i,x in ipairs(numbers) do
        for j,y in ipairs(numbers) do
            local z=numbers[(i*j)%#numbers+1]
            a.scale=x; a.bias=y
            print(f(x,y))
            print(k(z),g(x,y,z),s(i,j+1,x),compare(x,y))
            print(read({x=x,y=y},{x=y,y=x}))
        end
    end
    a.scale=nil
    setmetatable(a,{__index=function() return 10 end})
    print(k(5))
    local ok=pcall(f,1)
    print(ok,pcall(f,1,2,3))
end
run()
