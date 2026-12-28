local n=19
local function make(v)
    return function(x) return x+v end
end
local function add(a) return a+n end
for _, strip in ipairs{true,false} do
    local data=string.dump(add,strip)
    local bad,msg=load(data,"=wrong","t")
    print(bad,msg)
    local a=assert(load(data,"=first","b",17))
    local b=assert(load(data,"=second","b",37))
    print(a~=b,a(25),b(5),type(data),#data)
    collectgarbage()
    print(a(1),b(1),add(1))
end
local emit=string.dump(make)
local f=assert(load(emit))
local inner=f(7)
local inner2=assert(load(string.dump(inner),"=inner","bt",9))
print(inner(20),inner2(20))
local values={}
for i=1,80 do
    values[i]=string.dump(add,i%2==0)
end
collectgarbage("collect")
local total=0
for i,b in ipairs(values) do
    total=total+assert(load(b,"=copy","b",i))(3)
end
print(total)
local original=string.dump(add,true)
local copied=("."..original):sub(2)
print(original==copied,assert(load(copied,"=copied","b",22))(20))
