local n = math.tointeger(arg[1]) or 120000
local Particle = {}
Particle.__index = Particle
function Particle:move()
    self.x = self.x + self.vx
    self.y = self.y + self.vy
end

local particles = {}
for i = 1, n do
    particles[i] = setmetatable({
        x = 0.5 * i, y = 1.0 - i,
        vx = 0.25 * (i % 9), vy = -0.125 * (i % 11)
    }, Particle)
end

for step = 1, 12 do
    for i = 1, n do particles[i]:move() end
end
local total = 0.0
for i, p in ipairs(particles) do
    total = total + p.x - p.y
end
print(#particles, total)
