local first = ...
return function(x)
    first = first + step
    return first + x
end
