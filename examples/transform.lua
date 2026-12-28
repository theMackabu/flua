local input = arg[1] or "region=west; owner=release; build=207"
local output, changed = input:gsub("([%w_]+)%s*=%s*([%w_]+)", "%1: <%2>")
print(output)
print("changed", changed)
