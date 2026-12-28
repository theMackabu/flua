local mt={}
local function vector(x,y)
    return setmetatable({x=x,y=y},mt)
end
local methods={length2=function(self) return self.x*self.x+self.y*self.y end}
mt.__index=methods
mt.__add=function(a,b) return vector(a.x+b.x,a.y+b.y) end
mt.__mul=function(k,v) return vector(v.x*k,v.y*k) end
mt.__sub=function(a,b) return vector(a.x-b,a.y-b) end
mt.__unm=function(a,b) assert(rawequal(a,b));return vector(-a.x,-a.y) end
mt.__len=function(v) return v:length2() end
mt.__eq=function(a,b) return a.x==b.x and a.y==b.y end
mt.__lt=function(a,b) return a:length2()<b:length2() end
mt.__le=function(a,b) return a:length2()<=b:length2() end
mt.__tostring=function(v) return "("..v.x..","..v.y..")" end
mt.__concat=function(a,b) return tostring(a)..tostring(b) end
mt.__call=function(a,d) return a.x+d,a.y+d end
local p,q=vector(3,4),vector(-1,9)
local r=p+q
print(#p,rawlen(p),p:length2(),r,-p,p-1,2*q,p(10))
print(p<q,p<=q,p==q,p==vector(3,4),rawequal(p,vector(3,4)))
print("p="..p,q.."!",p..q)
mt.__add=function(a,b) return a.x+b.y end
print(p+q)
assert(getmetatable(r)==mt)
assert(setmetatable(r,nil)==r)
print(getmetatable(r),r.length2)
local hits=0
local proxy=setmetatable({fixed=3},{
    __index=function(t,k) hits=hits+1; return "missing "..k end,
    __newindex=function(t,k,v) hits=hits+1;rawset(t,k,v*2) end,
    __metatable="private"
})
print(proxy.name,rawget(proxy,"name"),getmetatable(proxy))
proxy.fixed=10
proxy.name=14
print(proxy.fixed,proxy.name,hits,rawset(proxy,"n",42)==proxy)
local target={}
local alias=setmetatable({},{__index=target,__newindex=target})
alias.answer=42
print(alias.answer,target.answer,rawget(alias,"answer"))
local function show(x)
    return assert(x,1,2)
end
print(show(42))

local calls=0
local function eq(a,b)
    calls=calls+1
    return rawequal(a,arg) or rawequal(b,math)
end
local function order(a,b)
    print(math.type(a),math.type(b))
    return math.type(a)=="float" or math.type(b)=="float"
end
local special=setmetatable({},{__eq=eq,__lt=order,__le=order})
print(special==math,arg==special,special==string,table==special,calls)
print(special==special,special==1,rawequal(special,math),math==arg,calls)
print(special<1.0,1.0<special,special<=-2.0,-2.0<=special)
print(special<1,1<special,special<=-2,-2<=special)
