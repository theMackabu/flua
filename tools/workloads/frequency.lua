local text=("blue RED red;Green blue amber red sky blue\n"):rep(22000)
local counts={}
local total=0
for token in text:gmatch("%a+") do
    local key=token:lower()
    counts[key]=(counts[key] or 0)+1
    total=total+1
end
print(total,counts.red,counts.blue,counts.green,counts.amber,counts.sky)
