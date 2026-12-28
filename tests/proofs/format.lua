local n=math.tointeger(arg[1]) or -93
local s=arg[2] or "greeting"
local b=arg[3]
print(string.format("x=%d %#x %+d (%04d) %u %.2f (%-10.4s) %%",n,n,n,n,n,n/8,s))
print(("s=%s quoted=%q tails=%s/%s"):format(s,s.."\0".."3\n\\\t\"λ",b,n>0))
print(("%#08X %o %c %c %s"):format(n,n, n & 255, n-n, n*n))
print(("%12s.%02d%s%s"):format(s,n,s:reverse(),n>0))
print(("%q"):format(s.."\r\0\9x\12\17\31\127"))
print(#string.format("size %+04d %.7g %10.3s %q",n,n+0.25,s,s.."\0x"))
print(("%s\0%s"):format(s,"b\0c"))
local total=0
for i=1,1000 do
    local row=("%-8.5s: %04d, %7.2f"):format(s,i,i/8)
    total=total+#row
end
print(total)
