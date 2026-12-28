local function linear(x,n)
    if n<=0 then return x end
    return linear(x+1,n-1)+2
end
print(linear(3,5000),linear(7,-1),linear(33,0x8000000000000000))
local old=linear
linear=function(x,n) return x-n end
print(old(5,11))
local function mutable(n,x)
    if n<1 then return x end
    if n>30 then n=22 end
    return mutable(n-1,x+1)+n
end
print(mutable(91,4))
local function progress(n,flag)
    if n<=0 then return flag end
    local k=n-1
    if flag<1 then k=n end
    return progress(k,flag+1)+1
end
print(progress(30,0))
local function different(n,x)
    if n<=0 then return x end
    return different(n-1,x+0.5)+x
end
print(different(15,3))
local function guarded(n,den)
    if n<=1 then return den end
    return guarded(n-1,den-1)+n//den
end
local ok,err=pcall(guarded,5,2)
print(ok,type(err))
local count=0
debug.sethook(function() count=count+1 end,"c")
local value=old(1,2)
debug.sethook()
print(value,count>0)
