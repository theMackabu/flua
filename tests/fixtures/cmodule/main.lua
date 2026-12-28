local m, source = require "native.calc"
print(source, m.twice(21))
print(m.apply(function(a, b) return a + b, a - b end, 7, 1))
print(require "native.calc" == m)
