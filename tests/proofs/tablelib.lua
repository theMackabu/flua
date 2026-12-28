local t=require"table"
local e=t.create(5,2)
local p=t.pack("a",nil,"c",42,true)
print(p.n,t.unpack(p,1,p.n))
t.insert(e,"first")
t.insert(e,"third")
t.insert(e,2,"second")
print(t.concat(e,", "),t.remove(e,2),t.concat(e,"/"))
print(t.move(e,1,2,2,e)==e,t.concat(e,":"))
print(t.move(e,2,3,1,e)==e,t.concat(e,":"))
local nums={2,1,10,-4,8,1}
local copy={}
assert(t.move(nums,1,6,1,copy)==copy)
t.sort(copy)
print(t.concat(nums,","),t.concat(copy,","),t.concat(copy,1,3,5))
t.sort(e)
print(t.unpack(e))
local obj,fn={},function()end
local d={[true]="a",[obj]="b",[fn]="c",[2.0]="d",[-0.0]=7,[-1.5]="last"}
print(d[true],d[obj],d[fn],d[2],d[0],d[-1.5],d[nil])
print("4"+3,10-"1",2*"1.5","7"//-3,-"3","7"%2)
print(rawlen(e),t.unpack(e,2,1))
local r=t.move({"min","max"},1,2,math.maxinteger-1,{})
print(t.unpack(r,math.maxinteger-1,math.maxinteger))
