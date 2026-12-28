local text=("path=/logs;status=204;time=137;size=87\n"):rep(16000)
local _,count=text:gsub("(%a+)=(%d+)","%2:%1")
local out=text:gsub("(%a+)=(%d+)","%2:%1")
print(#out,count,out:sub(1,30))
