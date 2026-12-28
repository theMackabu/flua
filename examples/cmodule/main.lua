local calc, origin = require "native.calc"
local function nextPair(x) return x + 1, x - 1 end
print(origin, calc.twice(21))
print(calc.apply(nextPair, 7))
print(calc == require "native.calc")
