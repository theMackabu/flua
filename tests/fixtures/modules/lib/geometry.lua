local name = ...
local ops = require "lib.ops"
local function length2(x, y)
    return ops.square(x) + ops.square(y)
end
return { name = name, length2 = length2 }
