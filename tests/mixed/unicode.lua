local function read(s)
    local v=0
    for i,c in utf8.codes(s) do v=v+i*c end
    return v
end
local function first(s)
    local v=0
    for i,c in utf8.codes(s) do
        v=v+c
        break
    end
    return v
end
local function check(s)
    local ok, result=pcall(read,s)
    local one, code=pcall(first,s)
    print(ok,ok and result or -1,one,one and code or -1,utf8.len(s))
end
for _,s in ipairs{"","a","xλひ🙂","\0\x7f", "\xff","\x80","a\x80","\xc2",
                   "\xc0\x80", "\xe0\x80\x80", "\xed\xa0\x80","\xf4\x90\x80\x80",
                   "\xf0\x81\x81\x81", "valid then bad\xfe", "你好\x00\xff", utf8.char(0x1fffff)} do
    check(s)
end
local hits=0
local original=utf8.codes
utf8.codes=function(s)
    return function(_,i)
        hits=hits+1
        if i<4 then return i+1,i*7 end
    end,s,0
end
print(read("abc"),hits)
utf8.codes=original
local total=0
for i,c in utf8.codes(utf8.char(0xd800,0x1fffff),true) do total=total+i*c end
print(total)
