local geometry, source = require "lib.geometry"
local point = geometry.point(3, 4)
print(geometry.name, source)
print(point:length2(), require("lib.geometry") == geometry)
