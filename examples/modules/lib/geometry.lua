local name = ...
local ops = require "lib.ops"
local M = {name = name}

function M.point(x,y)
    local p = {x=x, y=y}
    function p:length2()
        return ops.square(self.x) + ops.square(self.y)
    end
    return p
end
return M
