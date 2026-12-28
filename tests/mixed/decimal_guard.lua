local text=arg[1] or "a=1;bb=23"
print("before")
for key,value in text:gmatch("(%a+)=(%d+)") do
    local n=tonumber(value)
    print(key,n,math.type(n))
end
