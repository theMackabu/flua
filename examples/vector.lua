local Vector = {}
Vector.__index = Vector

local function vec(x, y)
    return setmetatable({x=x, y=y}, Vector)
end

function Vector.__add(a, b)
    return vec(a.x + b.x, a.y + b.y)
end

function Vector:length()
    return math.sqrt(self.x*self.x + self.y*self.y)
end

function Vector:__tostring()
    return "(" .. self.x .. ", " .. self.y .. ")"
end

local v = vec(1, 1) + vec(2, 3)
print(v, v:length())
