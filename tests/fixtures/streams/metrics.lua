local counts = {}
local accepted, bad, total = 0, 0, 0
for line in io.lines() do
    local name, text = line:match("^([%a_][%w_]*)=(%d+)$")
    if name then
        local n = tonumber(text, 10)
        counts[name] = (counts[name] or 0) + n
        accepted, total = accepted + 1, total + n
    else
        bad = bad + 1
    end
end
local selected = arg[1] or "api"
print("rows", accepted, "rejected", bad, "sum", total)
print(selected, counts[selected] or 0)
