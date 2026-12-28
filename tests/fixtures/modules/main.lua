local module, origin = require "lib.geometry"
print(module.name, origin)
print(module.length2(3, 4), module == require "lib.geometry")
