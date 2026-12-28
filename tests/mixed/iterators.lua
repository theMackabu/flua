local function ipairs_sum(t)
    local x=0
    for i,v in ipairs(t) do x=x+i*v end
    return x
end
local function pairs_sum(t)
    local x=0
    for i,v in pairs(t) do x=x+i*v end
    return x
end
local function next_sum(t)
    local x=0
    for k,v in next,t do
        if k==4 then break end
        x=x+k+v
    end
    return x
end
local function floats(t)
    local s=0.0
    for i,v in ipairs(t) do s=s+i*v end
    return s
end
local function keys(t)
    local n=0
    for i in ipairs(t) do n=n+i end
    return n
end
local function spare(t)
    local total=0
    for i,v,nonexistent in pairs(t) do
        if nonexistent then error("extra") end
        total=total+i+v
    end
    return total
end
local function run(t)
    print(ipairs_sum(t),pairs_sum(t),floats(t),keys(t),spare(t))
end
run({})
run({1,2,3,4,5})
run({1.0,2.5,3.75})
run({1,2,nil,4,5})
run({1,2,3,"4",5})
run({1,nil,nil,nil,5})
run({[200000]=12, [1]=3, [2]=9})
run({[0]=1,[1]=11,[2]=3})
run(table.create(500))
local dense=table.create(1600)
for i=1,1200 do dense[i]=i%19 end
run(dense)
dense[1199]="99"
run(dense)
dense[2]=nil
print(pairs_sum(dense),ipairs_sum(dense))
print(next_sum({1,2,3,4,5}))
local hits=0
local t=setmetatable({1,2,3},{__index=function(_,k)
    hits=hits+1
    if k==4 then return 9 end
end})
print(ipairs_sum(t),hits)
local old=ipairs
ipairs=function(t)
    local function iter(s,i)
        hits=hits+1
        if i<#s then return i+1,s[i+1]*7 end
    end
    return iter,t,0,setmetatable({},{__close=function() hits=hits+1 end})
end
print(ipairs_sum({1,2,3}),hits)
ipairs=old
local a,b,c=ipairs({})
local function custom(t)
    local total=0
    for i,v in a,t,1 do total=total+i*v end
    return total
end
print(custom({3,4,5}))
local closed=0
local function with_close(t)
    local total=0
    local closer=setmetatable({},{__close=function()closed=closed+1 end})
    for i,v in a,t,0,closer do total=total+i*v end
    return total
end
print(with_close({11,12}),closed)
local counter=0
debug.sethook(function() counter=counter+1 end,"",1)
local result=ipairs_sum({1,2,3})
debug.sethook()
print(result,counter>10)
