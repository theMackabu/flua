local text=("status=204;size=6789;retry_ms=128;bad=- latency = 42\n"):rep(25000)
local sum,count=0,0
for name,digits in text:gmatch("([%a_][%w_]*)%s*=%s*(%d+)") do
    count=count+1
    sum=sum+tonumber(digits)+#name
end
print(count,sum)
