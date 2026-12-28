local function score(x,y)
    local a={x=x,y=y}
    local b={a.x*3,a.y+1}
    return b[1]+b[2],#b
end
local function pair(x)
    local p={x,x+3}
    return p[1]*p[2]
end
local function publish(x)
    local p={v=x}
    return p
end
print(score(7,9))
print(score(1.5,-2))
print(score(5,3.25))
print(score("9",6))
print(pair(1.25))
print(publish(7).v)
local a,b=pcall(score,"not a number",2)
print(a,type(b))
