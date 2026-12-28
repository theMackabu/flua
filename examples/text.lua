local s = arg[1] or "Hello, FLua"
local normalized = s:lower()
local total = 0
for i = 1, #normalized do
    total = total + normalized:byte(i)
end
print("[" .. normalized:upper() .. "]", #s, total)
