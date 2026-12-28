local text = (arg[1] or "alpha 12, beta_2/9. gamma. delta! "):rep(60000)
local count, size, first = 0, 0, 0
for word in text:gmatch("[%a_]+") do
    count = count + 1
    size = size + #word
    first = first + word:byte(1)
end
print(count, size, first)
