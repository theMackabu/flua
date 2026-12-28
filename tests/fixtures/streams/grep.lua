local query = arg[1] or "Lua"
local row = 0
for line in io.lines() do
    row = row + 1
    local i, j = line:find(query, 1, true)
    if i then print(row, i, j, line) end
end
