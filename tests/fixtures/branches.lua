local function choose(ok)
    if ok then return 41 end
    return nil
end

local result = choose(true)
if result then
    print(result + 1)
end
print(choose(false) or "missing")
print(0 and "zero is truthy", not false)
