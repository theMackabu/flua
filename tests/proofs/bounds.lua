local function factorial(n)
    if n < 2 then return 1 end
    return n * factorial(n-1)
end
print(factorial(8))
local t = {2, 3.25, 4}
local total = 0
for i=1,4 do
    local x = t[i] or 0
    total = total + x
end
print(total)
local a,b=0x7fffffffffffffff,0x8000000000000000
print(a+1,b-1,b//-1,b%-1,a+1==b, b<a)
local k = 0
for i=b,b+4,2 do
    if i%3==0 then k=k+2 else k=k+1 end
end
print(k)
local x = 9007199254740993
local y = 9007199254740992.0
print(x==y,x>y,x~=y,x>1,not 0,not nil)
print(13&7,13|7,13~7,13>>2,13<<2,~a)
local test = "ok"
if test then
    print("here")
else
    error("cannot happen")
end
