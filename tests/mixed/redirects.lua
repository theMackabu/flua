local function test(n)
    local outer={}
    local proxy=setmetatable({},{__newindex=outer})
    local mt={__newindex=proxy}
    for i=1,n do
        local t=setmetatable({},mt)
        t.x=i
        t[1]=i*i
    end
    print(outer.x,outer[1],proxy.x)
end
test(math.tointeger(arg[1]) or 0)
test(401)
