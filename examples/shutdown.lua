collectgarbage("stop")
local mt = {
    __gc = function(resource)
        print("release", resource.name)
    end
}
local first = setmetatable({ name = "first" }, mt)
local second = setmetatable({ name = "second" }, mt)
print("using", first.name, second.name)
