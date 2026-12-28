local text = arg[1] or "rain, tea_2 and toast"
local words, bytes, longest = 0, 0, 0
for start, word, after in text:gmatch("()([%w_]+)()") do
    words = words + 1
    bytes = bytes + #word
    if #word > longest then longest = #word end
    print(start, after, word)
end
print("words", words, "bytes", bytes, "longest", longest)
