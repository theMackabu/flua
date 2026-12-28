local n = dofile("value.lua")
local next_value = assert(loadfile("step.lua", "t", { increment = 2 }))
print(n, next_value(n), assert(load("return 7 * 6"))())
