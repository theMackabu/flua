local n=math.tointeger(arg[1]) or 27
local t={x=1,y=2,weight=1.25}
local q=t
if n<0 then
    q.x=-n
    t.y=t.x+1
else
    q.y=t.y+n
end
local total=0
for i=1,n do
    if (i & 1)==0 then
        t.x=q.x+i
        if q.y%3==2 then
            q.y=t.x+t.y
        else
            q.y=q.x*3
        end
        t.weight=q.weight+0.125
    elseif q.x%5==1 then
        t.y=q.y+t.x
        q.weight=q.weight-0.25
    else
        if t.x<100 then
            q.x=t.x+t.y
        else
            q.x=t.y//3
        end
    end
    total=total+t.x-q.y
end
print(t.x,t.y,q.weight,total)
local function advance(limit)
    for i=1,limit do
        if i%3==2 then q.x=q.x+1 end
        if i>5 then t.y=t.y+q.x else q.y=0 end
    end
end
advance(n)
print(t.x,t.y)
