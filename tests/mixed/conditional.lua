print("once")
local x = tonumber(arg[1])
if not x then
    print(assert(load("return 'loaded'"))())
else
    local n = math.tointeger(arg[2]) or 17
    local ok, result = pcall(function()
        local s = ("ab"):rep(n, "\0")
        return #s
    end)
    print(x+x, ok, ok and result or "too large")
end
