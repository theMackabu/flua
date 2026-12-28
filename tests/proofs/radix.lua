local text=arg[1] or "1"
local a=tonumber(text,2)
local b=tonumber(text,16)
local c=tonumber(text,36)
print(a,b,c)
print((a or 0) ~ (b or -1), (c or 1) * 5)
