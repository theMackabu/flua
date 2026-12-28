local s = utf8.char(0,1,0x7f,0x80,0x7ff,0x800,0xd7ff,0xe000,0xffff,0x10000,0x10ffff)
local iter, input, key = utf8.codes(s)
for i,c in iter,input,key do print(i,c) end
local repeated=(s.."🙂あλ"):rep(4200, "\0")
local total, points=0,0
for index,code in utf8.codes(repeated) do
    total=(total+index*code)&0xffffffff
    points=points+1
end
print(#repeated,utf8.len(repeated),total,points)
for pos in utf8.codes("") do print("unreachable", pos) end
print(utf8.len("\x80"))
