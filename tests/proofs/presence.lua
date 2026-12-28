local name,hex=...
if not name then
    print("absent")
    return
end
print("present", name:upper(), #name)
if not hex then
    print("no number", name:reverse())
    return
end
local n=tonumber(hex,16)
print(n,math.type(n),name..": "..hex)
