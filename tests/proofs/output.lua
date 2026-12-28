local n=tonumber(arg[1]) or 11
local sep=arg[2] or " / "
local ints, reals={},{}
io.write(_VERSION," ",type(io.stdout)," ",n,"\n")
for i=1,n do
    ints[i]=i*i-12
    reals[i]=i/8
    io.stdout:write(i,":",reals[i],"|")
end
io.stdout:flush()
print()
local glue="{"..sep.."}"
local row=table.concat(ints,glue)
local floats=table.concat(reals,sep)
print("ints="..row)
print("floats="..floats)
print("again="..row)
print("len="..#table.concat(ints,sep:upper()))
io.write(table.concat({sep,n,n*2,n/4,sep:upper()},":",1,4),"\n")
io.flush()
