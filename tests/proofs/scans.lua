local s=arg[1] or " a,b,c; 89xy!λ  FOO"
local text=s.."\0".."\xff \r\n" ..s
local n,checksum=0,0
for pos,word,after in text:gmatch("()([%w_]+)()") do
    n=n+1
    print(pos,word,after,#word,word:upper(),word:sub(-2),rawlen(word),type(word))
    print(("word=%s"):format(word),word:byte())
    for j=1,#word do checksum=checksum+word:byte(j) end
end
local total=0
local it=string.gmatch(text,"[^,;]+")
for part in it do total=total+#part end
local count=0
for x in text:gmatch(".") do count=count+x:byte(1) end
local zeros=0
for p in text:gmatch("()%z") do zeros=zeros+p end
local digits=0
for last in s:gmatch("%d+()") do digits=digits+last end
local matches=0
for v in s:gmatch("%w") do
    if v=="a" then matches=matches+1 end
end
for v in ("abc"):gmatch("[^abc]") do print("impossible",v) end
print(n,checksum,total,count,zeros,digits,matches,#text)
