local function score(a,b) return a.weight+b.weight end
local function add(x,y) return x+y end
local function build(n)
    local t = {weight=n}
    return t
end
local finalized,closed=0,0
local mt={
    __gc=function(t) finalized=add(finalized,score(t,{weight=1})) end,
    __close=function(t) closed=add(closed,t.weight) end
}
for _,mode in ipairs({"incremental","generational"}) do
    collectgarbage(mode)
    local weak=setmetatable({},{__mode="v"})
    local function work()
        local t <close> = setmetatable(build(4), mt)
        weak[1]=t
        collectgarbage("collect")
        assert(weak[1]==t)
        print(score(t,build(2)))
    end
    work()
    collectgarbage("collect")
    collectgarbage("collect")
    print(mode, weak[1]==nil, finalized,closed)
end
