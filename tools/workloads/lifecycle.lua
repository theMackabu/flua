local seen, finalized = 0, 0
local weak = setmetatable({}, {__mode = "v"})
local access = {__index = function(t, key) return t.value + #key end}
local mt = {__gc = function() finalized = finalized + 1 end}

local function batch(first, count)
    for i = first, first + count - 1 do
        local a = setmetatable({value = i}, access)
        weak[i] = setmetatable({item = a}, mt)
        seen = seen + a.missing
    end
end

for i = 1, tonumber(arg[1]) or 10 do
    batch(i * 5000, 5000)
    collectgarbage("collect")
end
collectgarbage("collect")
print(seen, finalized, next(weak) == nil)
