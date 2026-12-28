local needle = arg[1] or "Lua"
local line_number = 0
for line in io.lines() do
    line_number = line_number + 1
    local first = line:find(needle, 1, true)
    if first then print(line_number, first, line) end
end
