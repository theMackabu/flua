local text = ("aβc二𐍈🙂hi\0"):rep(60000)
local total = 0
for pos, code in utf8.codes(text) do total = (total + pos*code) & 0xffffffff end
print(utf8.len(text), total)
