local function squares(n)
    for i=1,n do
        coroutine.yield(i*i)
    end
    return "done"
end

local nextSquare = coroutine.wrap(squares)
print(nextSquare(4), nextSquare(), nextSquare(), nextSquare(), nextSquare())
