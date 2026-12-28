local function inspect(t, s)
    local names = {}
    for k in pairs(t) do names[#names+1]=k end
    table.sort(names)
    print(type(rawget(t, s)), table.concat(names, " "))
end
inspect(math, "random")
inspect(table, "unpack")
inspect(utf8, "codepoint")
inspect(coroutine, "isyieldable")
inspect(os, "date")
local name = arg[1] or "sub"
print(("abcdef")[name]("abcdef", 2, 4))
local captured = "captured"
local function sub() return captured.reverse(captured) end
print(sub())
