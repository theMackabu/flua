local function check(subject, pattern)
    local ok, i, j, a, b = pcall(string.find, subject, pattern)
    print(ok, i, j, a, b)
end

local prefix = string.rep("ab", 96)
for _, repeat_op in ipairs({"*", "+", "-"}) do
    for _, tail in ipairs({"$", "b?$", "a?b$","%a?%d$", "%$$", "%z$", "%b()$", "%f[%d]%d$",
                           "(%a)%1$", "[ab]?%d$", "%1$", "[ab$", "()$", "b?x", "%", "b*$"}) do
        for _, end_text in ipairs({"", "7", "$", "\0", "(x)", "b", "xx"}) do
            check(prefix .. end_text, "^." .. repeat_op .. tail)
        end
    end
end
check(string.rep("a", 4096) .. "b", "^a-.?b$")
check("aabaa" .. prefix, "^a-b$")
check(prefix, "^[ab]-.?b$")
check(prefix, "^%a-.?b$")
local ok, err = pcall(string.find, string.rep("a", 480), "^" .. string.rep("a?", 199) .. "a*.?$")
assert(not ok and err:find("pattern too complex", 1, true))

for _, s in ipairs({"", "a", "ab", "\0\255a"}) do
    for _, sep in ipairs({"", "\0", "xy"}) do
        for _, n in ipairs({-1, 0, 1, 2, 3, 15, 16, 17, 513}) do
            local parts = {}
            for i=1,n do parts[i] = s end
            assert(string.rep(s, n, sep) == table.concat(parts, sep))
        end
    end
end
print(pcall(string.rep, "ab", math.maxinteger))
