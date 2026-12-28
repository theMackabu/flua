import argparse
import concurrent.futures
import os
import random
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from flua_targets import BUILD, IMAGE_VARIABLES, ROOT, TARGETS

HOST = (BUILD / "host").read_text().strip()
REF = Path(os.environ.get("FLUA_REFERENCE", BUILD / "lua55")).resolve()

BOUNDS = (
    -9223372036854775808,
    -9223372036854775807,
    -(2**53 + 1),
    -(2**32),
    -129,
    -64,
    -1,
    0,
    1,
    63,
    127,
    2**31,
    2**32 + 1,
    2**53 + 1,
    2**63 - 2,
    2**63 - 1,
)


def numeral(x):
    return f"0x{x & ((1 << 64) - 1):016x}"


def op(r, x, y):
    return r.choice(
        [
            f"({x} + {y})",
            f"({x} - {y})",
            f"({x} * {y})",
            f"({x} ~ {y})",
            f"({x} | {y})",
            f"({x} & {y})",
            f"({x} << {y})",
            f"({x} >> {y})",
            f"({x} // ({y} | 1))",
            f"({x} % ({y} | 1))",
        ]
    )


def flow(r):
    x, y = r.sample(BOUNDS, 2)
    a = op(r, "a", op(r, "b", "i"))
    b = op(r, "b", op(r, "a", str(r.choice([-63, -2, 0, 1, 6, 31, 62, 63, 64, 65]))))
    return (
        f"""
local function work(a,b,n)
    local i=0
    while i<n do
        if i%3==0 then a={a}
        elseif (b & 7) < 4 then b={b}
        else a,b=b,a ~ i end
        i=i+1
        if i%19==0 and a==b then break end
    end
    return {op(r, "a", "b")}
end
local seed=math.tointeger(arg[1]) or 3
print(work({numeral(x)},{numeral(y)},seed),work(seed,{numeral(x)},257))
""",
        [str(r.randint(3, 120))],
        False,
    )


def sequence(r):
    n = r.choice(["0", "1", "3", "74", "-3", "300.2", "980.5", "2048", "bad"])
    return (
        f"""
local n=tonumber(arg[1]) or 1200
local a,b={{}},{{}}
local alias=a
for i=1,n do
    a[i]={op(r, "i", str(r.randint(1, 128)))}
    b[i]={op(r, "i", "a[i]")}
    alias[i]={op(r, "a[i]", "b[i]")}
end
local t,u=0,1
for i=#a,1,-{r.randint(1, 5)} do
    u=u~b[i]
    t={op(r, "t", "alias[i]")}
end
for i,v in ipairs(b) do t=t+(v~i) end
print(#alias,#b,t,u)
""",
        [n],
        False,
    )


def captured(r):
    n = r.randint(1, 7)
    return (
        f"""
local fs={{}}
for i=1,{n} do
    local base=i*{r.randint(-5, 5)}
    fs[i]=function(a,...xs)
        base={op(r, "base", "a")}
        return base, xs.n, xs[1]
    end
end
local f=fs[{r.randint(1, n)}]
print(f(17,"arg",nil))
local name,old=debug.getupvalue(f,1)
print(name,old)
debug.setupvalue(f,1,0x7fffffffffffffff)
print(f({r.randint(-6, 6)}))
debug.upvaluejoin(f,1,fs[1],1)
print(f(8),fs[1](3,"last"))
""",
        [],
        False,
    )


def meta(r):
    x = r.randint(-500, 500)
    k = r.randint(-82, 80)
    return (
        f"""
local receiver={{}}
local log=0
local mt={{__index=receiver,__newindex=function(t,key,v)
    log=log+1
    rawset(t,key,v+1)
end}}
mt.__add=function(a,b)
    log=log+{k}
    return {op(r, "a.v", "b")}
end
mt.__sub=function(a,b) return a.v-b end
mt.__shl=function(a,b) return a << b.v end
mt.__len=function(a) return a.v end
local t=setmetatable({{}},mt)
receiver.v={x}
print(t.v,t+{k},t-{k if k >= 0 else "(" + str(k) + ")"},#t,log)
t.v={r.randint(0, 80)}
print(t+1,rawget(t,"v"),log,(3<<t))
t.v=nil
print(#t,log)
""",
        [],
        False,
    )


def schedule(r):
    n = r.randint(2, 6)
    return (
        f"""
local task=coroutine.create(function(a)
    local s=a
    local function edit(delta) s=s+delta;return s end
    for i=1,{n} do
        local y=coroutine.yield(edit,s,i)
        s={op(r, "s", "y")}
    end
    return s
end)
for j=1,{n} do
    local ok,edit,b,i=coroutine.resume(task,j+{r.randint(0, 500)})
    print(ok,b,i,edit({r.randint(-5, 5)}),coroutine.status(task))
end
print(coroutine.resume(task,20))
print(coroutine.close(task))
""",
        [],
        False,
    )


def mixed(r):
    x, y = r.sample(BOUNDS, 2)
    d = r.randint(3, 11)
    return (
        f"""
local function step(a,b) return {op(r, "a", "b")} end
local function mixed(n,a)
    local tag=type(a)
    local total=a
    for i=1,n do total=step(i,total) end
    return tag,total
end
local function read(t,n)
    local a=0
    for i=1,n do a=a+t[i] end
    return a
end
print(mixed(500,{numeral(x)}))
local x={{}}
for i=1,256 do x[i]=i%{d} end
print(read(x,#x))
x[150]=nil
local misses=0
setmetatable(x,{{__index=function()misses=misses+1;return {numeral(y)} end}})
print(read(x,256),misses)
step=assert(load("return function(x,y) return x+y end"))()
print(mixed(256,3))
""",
        [],
        True,
    )


def floating(r):
    values = (0.25, 1.25, 0.5, 1.75, -0.5, -1.5)
    lower, upper = r.sample(values, 2)
    return (
        f"""
local function sum(lo,hi,step)
    local s=0.0
    for x=lo,hi,step do
        if x<0 then s=s+x*x else s=s-x/2 end
    end
    return s
end
local function sign(a,b)
    if a<b then return -1
    elseif a==b then return 0
    elseif a>b then return 1 end
    return 2
end
print(sum({lower},{upper},0.125),sum({lower},{upper},-0.25))
print(sign({numeral(r.choice(BOUNDS))},9007199254740992.0),sign(-0x1p63,math.mininteger))
print(sign(0/0,3),sign(1.0,0/0))
""",
        [],
        False,
    )


def protected(r):
    reason = r.choice(
        ["nil", "false", "42", "'not enough memory'", "'message'", "arg[1]"]
    )
    mapped = r.choice(["nil", "false", "e", "type(e)", "arg[1]", ""])
    return (
        f"""
local x=0
local function f(ok,n)
    x=x+n
    if ok then return x,n end
    error({{value=x}},0)
end
local function handler(e)
    x=x+{r.randint(-5, 10)}
    return e.value+x
end
print(pcall(f,true,{r.randint(-500, 500)}))
print(xpcall(f,handler,false,{r.randint(-500, 500)}),x)
local worked,r=pcall(f,false,3)
print(worked,r.value,x)
local function fail()
    local resource <close> = setmetatable({{}},{{__close=function(_,e) print("close",e) end}})
    error({reason},0)
end
local function map(e) print("handler",e); return {mapped} end
print(xpcall(fail,map))
local thread=coroutine.create(function()
    return xpcall(function() coroutine.yield(1); fail() end,map)
end)
print(coroutine.resume(thread))
print(coroutine.resume(thread))
""",
        r.choice([[], [""], ["mapped"], ["not enough memory"]]),
        False,
    )


def ordinary(r):
    seq = [str(r.randint(-150, 150)) for _ in range(r.randint(3, 21))]
    end = len(seq) - 1
    return (
        f"""
local a={{{",".join(seq)}}}
local b=table.move(a,1,{end},2,a)
print(rawequal(a,b),table.concat(a,":"))
table.sort(a)
table.insert(a,2,{r.randint(-100, 100)})
print(table.remove(b,3),table.concat(a,","),#a)
local packed=string.pack("<I2i2",{r.randint(1, 60000)},{r.randint(-30000, 30000)})
print(string.unpack("<I2i2",packed))
""",
        [],
        False,
    )


def strings(r):
    value = r.choice(["", "x", "Yz", "Lambda λ🙂", "' \" \n\t\r", "abc" * 70])
    n = r.randint(-25, 25)
    return (
        f"""
local s=arg[1] or ""
local n=math.tointeger(arg[2]) or 3
local a=(s.."\\0"..n):sub({r.randint(-16, 3)}, {r.randint(-8, 20)})
local b=(a.."\\0"..s):rep({r.randint(1, 12)}, "<>")
local total=0
for j=1,#b do total={op(r, "total", "b:byte(j)")} end
print(#a,#b,total,a,b:reverse(),a:lower(),a:upper())
print(("%q %s %#x %+06d %c %9.3f %%"):format(a,b,n,n,n,n/8))
local test=arg[3]==nil
print(test,not test,n<0, s==a, b>=s, s<=a, a~=s)
io.write("value=",n,":",table.concat({{s,a,b,n, n*n}}, ", "),"\\n")
""",
        [value, str(n)] + (["third"] if r.randint(0, 1) else []),
        False,
    )


def iterators(r):
    prefix = r.randint(-8, 8)
    limit = r.randint(2, 12)
    return (
        f"""
local count=0
local function nextval(n,i)
    if i<n then return i+1,(i+{prefix})*3 end
end
local function source(n)
    return setmetatable({{}},{{__pairs=function()
        local closer=setmetatable({{}},{{__close=function(_,reason)
            count=count+1;print("done",count,reason)
        end}})
        return nextval,n,0,closer
    end}})
end
local function walk()
    for i,v in pairs(source({limit})) do
        if i=={r.randint(1, limit)} then {r.choice(["break", "return v", 'error("early",0)'])} end
        print(i,v)
    end
end
print(pcall(walk),count)
local vals={{{",".join(str(r.choice([1, False, 7, -4, 0, 42, "nil"])).lower() for _ in range(12))}}}
for i,v in pairs(vals) do print(i,v);vals[i]=nil end
print(next(vals))
""",
        [],
        False,
    )


def lifetimes(r):
    return (
        f"""
local ints,floats={{}},{{}}
local n=tonumber(arg[1]) or 16
local sep=arg[2] or "--"
for i=1,n do
    ints[i]={op(r, "i", str(r.randrange(7, 80)))}
    floats[i]=i/{r.choice([2, 4, 8, 16])}
end
local a=table.concat(ints,sep)
local b=table.concat(floats,"\\x00")
local i=0
for k=1,#a do i=i+a:byte(k) end
if #arg>1 then print("enter "..a..sep) else print("skip "..b) end
print("sum "..i, a..b, "len "..#b)
print(#table.concat(ints,sep:reverse()),#table.concat(floats,sep:upper()), #ints, #floats)
""",
        [r.choice(["0", "1", "19", "-25", "35.75", "170", "bad"])]
        + ([r.choice(["λ", "", ":"])] if r.randint(0, 1) else []),
        False,
    )


def scripts(r):
    return (
        f"""
local function create(offset)
    local chunk=assert(load("return function(a) return a*{r.randint(1, 80)}+offset end", "=fresh", "t", {{offset=offset}}))
    return chunk()
end
local a=create({r.randint(-90, 90)})
local b=create({r.randint(-90, 90)})
print(a(19),b(22),a~=b,debug.getinfo(a,"S").source)
local capture={r.randint(-40, 60)}
local function stored(x)return x+capture end
local data=string.dump(stored,true)
local x=assert(load(data,"=stored","b",4))
print(stored(19),x(22),x~=stored,#data)
""",
        [],
        False,
    )


def conditional(r):
    return (
        f"""
local n=tonumber(arg[1])
print("start")
if n then
    local ok,result=pcall(function()
        return ("{r.choice(["abc", "λ", "rt"])}"):rep(n,"\\0---")
    end)
    if ok then print(ok,#result) else print("error") end
else print(assert(load("return 20+22"))()) end
""",
        [r.choice(["0", "1", "-3", "2.5", "30.0", "43", "X", "9223372036854775807"])],
        True,
    )


def aliasing(r):
    return (
        f"""
local x={r.randint(-50, 50)}
local t={{x=x}}
local function inc(a) x=x+a; return x end
local function sum(n)
    local s=0
    for i=1,n do
        local v=t.x
        s=s+v+inc(i)
    end
    return s,x
end
print(sum(30))
local old=inc
inc=function(a) t.x=t.x+2;return a*x end
print(sum(12))
inc=old
debug.setupvalue(old,1,5)
print(sum({r.randint(40, 120)}))
""",
        [],
        True,
    )


def byte_scanner(r):
    start = r.choice([0, 1, 2, 3, -1, -2])
    return (
        f"""
local function add(s,limit)
    local value=0
    for i={start},limit do
        value={op(r, "value", "s:byte(i)")}
    end
    return value
end
local s=arg[1]
local function try(n)
    local ok,v=pcall(add,s,n)
    print(ok,ok and v or type(v))
end
try(#s);try(#s+1)
local old, count=string.byte,0
string.byte=function(t,i)
    count=count+1
    return old(t,i) or {r.randrange(20)}
end
try(#s+{r.randint(2, 12)})
print(count)
string.byte=old
""",
        [r.choice(["", "a", "λx🙂", "ABC" * 40])],
        True,
    )


def fused(r):
    left, right = r.sample(BOUNDS, 2)
    delta = r.randint(1, 5)
    return (
        f"""
local n=math.tointeger(arg[1]) or 31
local generator=coroutine.wrap(function()
    local a,b={numeral(left)},{numeral(right)}
    for i=1,n,{delta} do
        coroutine.yield(i,{op(r, "a", "i")})
        a,b=b,{op(r, "a", "b")}
    end
end)
local sum=0
for i,item in generator do sum={op(r, "sum", "item")} end
print(sum)
""",
        [str(r.choice([-5, 0, 1, 42, 100, 900]))],
        False,
    )


def explicit_resume(r):
    start, step = r.randint(-20, 20), r.choice([-4, -2, -1, 1, 2, 4])
    init = r.choice(BOUNDS)
    return (
        f"""
local n=math.tointeger(arg[1]) or 3
local co=coroutine.create(function()
    local total={numeral(init)}
    for i={start},n,{step} do
        coroutine.yield(i,{op(r, "total", "i")})
        total={op(r, "total", "i")}
    end
end)
local s=0
for i={start},n,{step} do
    local ok,k,item=coroutine.resume(co)
    assert(ok)
    s={op(r, "s", "item")}
end
print(s,coroutine.status(co))
print(coroutine.resume(co))
print(coroutine.status(co),coroutine.resume(co))
""",
        [str(r.randint(-600, 600))],
        False,
    )


def field_history(r):
    return (
        f"""
local n=math.tointeger(arg[1]) or 100
local p={{x={r.randint(-9, 9)},y={r.randint(-9, 9)}}}
local q=p
local result=0
for i=1,n do
    local tmp={{x=i}}
    result=result+tmp.x
end
for i=1,n do
    q.x={op(r, "p.x", "i")}
    for j=i,23 do
        p.y={op(r, "q.y", "j")}
        p.x={op(r, "q.x", "p.y")}
    end
    q.y={op(r, "p.x", "q.y")}
end
print(result,p.x,q.y)
""",
        [str(r.choice([-5, 0, 1, 10, 200]))],
        False,
    )


def deferred_stores(r):
    return (
        f"""
local function work(t,n,delta)
    for i=1,n do
        t.a={op(r, "t.b", "t.a")}
        t.b=t.a//(delta-i)
        if t.b%5==1 then t.a=t.b+i end
    end
end
local n={r.randint(10, 40)}
for _,d in ipairs({{1,n-1,n,n+1}}) do
    local p={{a={r.randrange(30)},b={r.randrange(30)}}}
    local ok=pcall(work,p,n,d)
    print(ok,p.a,p.b)
end
""",
        [],
        True,
    )


def classes(r):
    pattern = r.choice(
        [
            "%g",
            "%Z",
            "%a",
            "%s",
            "%D",
            "[A-Z0-9]",
            "[%w_]",
            "[^,;]",
            "[\\x01-\\xff]",
            "%.",
            ".",
        ]
    )
    suffix = r.choice(["", "+"])
    return (
        f"""
local text=(arg[1] or "abc").."\\0abc-42\\xff"
local n,s=0,0
for a,v,b in text:gmatch("()({pattern}{suffix})()") do
    n=n+1
    s=(s+v:byte()+#v)*31+a*b
    for i=1,#v do s=s~v:byte(i) end
end
print(n,s)
""",
        [r.choice(["", "a,bc;A1234!", "🙂 Ω", "word. 99", "x" * 250])],
        False,
    )


def unicode_points(r):
    codes = [
        r.choice([0, 127, 128, 255, 0x7FF, 0x800, 0xD7FF, 0xE000, 0x10000, 0x10FFFF])
        for _ in range(18)
    ]
    return (
        f"""
local s=utf8.char({",".join(map(str, codes))})
local total,n=0,0
for i,cp in utf8.codes(s) do
    total={op(r, "total", "cp")}+i
    n=n+1
end
print(n,total,utf8.len(s))
""",
        [],
        False,
    )


def finalizers(r):
    return (
        f"""
local x={r.randint(-10, 18)}
collectgarbage("stop")
local mt={{__gc=function(t)
    x={op(r, "x", "t.i")};print(t.i,x)
end}}
local w=setmetatable({{}},{{__mode="kv"}})
for i=1,{r.randint(3, 7)} do
    local o=setmetatable({{i=i}},mt)
    w[i]=o
    if i==2 then setmetatable(o,nil) end
end
print(x,w[1].i,collectgarbage("isrunning"))
""",
        [],
        False,
    )


def neighbors(r):
    lo, hi = r.randint(1, 8), r.randint(0, 7)
    inc = r.randint(1, 4)
    left, right = r.randint(0, lo - 1), r.randint(0, hi)
    reverse = r.randint(1 - hi, lo)
    bounds = r.choice([f"{lo},#a-{hi},{inc}", f"#a-{hi},{lo},-{inc}"])
    return (
        f"""
local n=math.tointeger(arg[1]) or 100
local a,b={{}},{{}}
for i=1,n do a[i]=i*i+3; b[i]=0 end
local total=0
for i={bounds} do
    local x,y=a[i-{left}],a[i+{right}]
    b[#b-i+({reverse})]={op(r, "x", "y")}
    total=total+x+y
end
for i=1,#b do total=total~b[i] end
print(#a,total)
""",
        [str(r.choice([-7, 0, 2, 3, 10, 17, 123, 211, 1600]))],
        False,
    )


def row_storage(r):
    field = op(r, "p.x", "p.y")
    update = op(r, "q.y", "p.x")
    return (
        f"""
local n=math.tointeger(arg[1]) or 15
local a={{}}
local function record(i)
    return {{x=i+{numeral(r.choice(BOUNDS))},y=i,active=i%{r.randint(2, 8)}==1,weight=i*0.125}}
end
for i=1,n do
    local p=record(i)
    a[i]=p
    p.x={field}
end
local total,count,s=0,0,0.0
for i,p in ipairs(a) do
    local q=a[i]
    if p.active then
        q.y={update}
        count=count+1
    else
        p.x={op(r, "p.x", "i")}
    end
    p.weight=q.weight+0.25
    total=total+q.x+p.y
end
for i=n,1,-1 do
    local p=a[i]
    s=s+p.weight
    total={op(r, "total", "p.x")}
end
print(#a,total,count,s)
""",
        [str(r.randint(-40, 1200))],
        False,
    )


def pattern_sequences(r):
    classes = [
        ("[a-c]", "abc"),
        ("[0-4]", "01234"),
        ("[A-D]", "ABCD"),
        ("[%s_]", " _\t"),
    ]
    pattern, chunks = [], []
    definite = r.randint(0, 2)
    for i in range(r.randint(3, 8)):
        atom, alphabet = classes[i % 4]
        quantifier = r.choice(["+", "+"] if i == definite else ["", "+", "*", "?"])
        pattern.append(atom + quantifier)
        chunks.append((alphabet, quantifier))
    subject = ""
    for _ in range(r.randint(10, 45)):
        subject += r.choice(["", ":", "\0b", "AC", "__a0D", "bdb", "4:"])
        for alphabet, quantifier in chunks:
            count = {
                "": 1,
                "+": r.randint(1, 6),
                "*": r.randint(0, 6),
                "?": r.randint(0, 1),
            }[quantifier]
            subject += "".join(r.choices(alphabet, k=count))
    text = "".join(f"\\x{ord(c):02x}" for c in subject)
    parts = "(" + pattern[0] + ")(" + "".join(pattern[1:-1]) + ")(" + pattern[-1] + ")"
    return (
        f"""
local text="{text}"
local total=0
for start,all,a,b,c,last in text:gmatch("()({parts})()") do
    print(start,#all,#a,#b,#c,last,a,b,c)
    total=total+all:byte(-1)+all:byte(1)
end
print(total)
""",
        [],
        False,
    )


def overlapping_repeats(r):
    atom = r.choice(["a", "[a-b]", "%a", ".", "[^:]", "%d"])
    pat = "".join(
        [
            "(" + atom + r.choice(["?", "*", "-", "+"]) + ")"
            for _ in range(r.randint(1, 3))
        ]
    )
    pat += r.choice(["a", "b", "%d", "[a-b]+", ":"])
    text = "".join(r.choices("aabc019:", k=r.randint(1, 58)))
    return (
        f"""
for a,b,c in ("{text}"):gmatch("{pat}") do
    print(a,b,c)
end
""",
        [],
        False,
    )


def substitutions(r):
    choices = [
        ("(%a+)=(%d+)", 2),
        ("()(%w+)()", 3),
        ("(%a?)(%a+)(%a)", 3),
        ("(.-)(%d)", 2),
        ("(.*):", 1),
        ("^([a-z]+)", 1),
        ("([%a_][%w_]*)%s*=%s*(%d+)", 2),
        ("%d", 1),
        ("((%d+)%d)", 2),
        ("(%s*):(%s*)", 2),
        ("(%z)", 1),
        ("[%d%a]+", 1),
        ("([a-z]*)=(%d*)", 2),
        ("^([a-z]+)=(%d+)$", 2),
        ("(.)()([a-z]-)$", 3),
        ("([A-Z].-)$", 1),
        ("(%s+)$", 1),
    ]
    pat, n = r.choice(choices)
    parts = ["%0", "%%", "x", "-", "\\x00", "\\xff", ":"] + [
        "%" + str(i) for i in range(1, n + 1)
    ]
    replacement = "".join(r.choices(parts, k=r.randint(0, 7)))
    chunks = [
        "abc=123 ",
        "\\xFF",
        "\\x00",
        "A=1",
        "x_4=9",
        "a=",
        "\t",
        "==",
        " :",
        "123456789",
    ]
    text = "".join(r.choices(chunks, k=r.randint(0, 26)))
    return (
        f"""
local n=math.tointeger(arg[1]) or 2
local text="{text}"
local out,count=text:gsub("{pat}","{replacement}",n)
print(count,#out,out)
local _,count2=out:gsub("{pat}","%0")
print(count2)
""",
        [str(r.choice([-3, 0, 1, 2, 12, 250]))],
        False,
    )


def searches(r):
    patterns = [
        "(%a+)=(%d+)",
        "()(%d+)()",
        "([%w_]+):(%a*)",
        "a*(ab)",
        "(.-)bb",
        "(%d*)x",
        "()%(.-%)()",
        "(a?)([ab]+)",
        "[^:]+",
        "^%w+",
        "%z",
        "%d",
        "",
        "a",
        "xyz",
        "a+b",
        "\\x00x",
        "(%w+)%s+(%w+)",
        "(%w+)$",
        "(%a+)(.-)$",
        "^(%a+)%s*=(%d+)$",
        "()(%w)()$",
    ]
    pat = r.choice(patterns)
    chunks = [
        "a=22",
        "foo:",
        "123:x",
        "(a123)",
        "aba",
        "Xabbb",
        "\\x00x",
        "\\xff",
        "AA=12",
        "_x0:B",
        " ",
    ]
    text = "".join(r.choices(chunks, k=r.randint(0, 28)))
    return (
        f"""
local s="{text}"
local first=math.tointeger(arg[1]) or 1
local x,y,a,b,c=s:find("{pat}",first)
print(x,y,a,b,c,type(a),type(c))
print("positions",s:find("{pat}",first))
print(select("#",7,s:match("{pat}",first)))
if x then print(y-x+1,s:sub(x,y)) else print("none") end
local p,q,r=s:match("{pat}",first)
print(p,q,r,p==nil,r==nil)
local plain,last=s:find("{pat}",first,true)
print(plain,last)
""",
        [
            str(
                r.choice(
                    [-9223372036854775808, 9223372036854775807, 0, 1, -1, 3, -12, 8, 20]
                )
            )
        ],
        False,
    )


def borrowed_matches(r):
    text = "".join(
        r.choices(
            ["a=2", "z=3", "API=12", "empty=", "18", " x", ""], k=r.randint(0, 12)
        )
    )
    expr = r.choice(["s", "s:upper()", "(s..s):lower()", "s:reverse():reverse()"])
    return (
        f"""
local s=arg[1] or ""
local key,num={expr}:match("(%a+)=(%d+)")
local value = num or "0"
local alias = key or "nil\\0key"
local result = value:match("^(%d+)$")
local reverse = s:reverse()
print(value,reverse,alias,key,num,result)
if result then
    print(tonumber(result,10),#result, result:byte(-1))
    for a in result:gmatch("%d$") do print(a) end
end
""",
        [text],
        False,
    )


def dictionaries(r):
    def quoted(data):
        return '"' + "".join(f"\\x{x:02x}" for x in data) + '"'

    vocabulary = [b"", b"\0", b"\xff", b"A\0b", b"a", b"a\0", b"AA"]
    letters = b"aAbBXxY9_12\0\xf1\x87"
    for j in range(r.randint(10, 85)):
        vocabulary.append(bytes(r.choices(letters, k=r.randint(1, 24))))
    first = r.choice(vocabulary)
    text = b";".join(vocabulary + r.choices(vocabulary, k=35)) + b";"
    casing = r.choice(["", ":lower()", ":upper()"])
    step = r.choice([-1, 0, 1, 19])
    probes = ",".join(f"t[{quoted(k)}]" for k in r.sample(vocabulary, 8))
    return (
        f"""
local t={{}}
local alias=t
local n=0
for w in ({quoted(text)}):gmatch("([^;]*);") do
    local key=w{casing}
    local old=alias[key]
    if old==nil then n=n+1 end
    t[key]=(old or {numeral(r.choice(BOUNDS))})+({step})
end
local saved=t[{quoted(first)}]
alias[{quoted(first)}]=0
for i=1,240 do t["after."..i]=i+7 end
print(n,#t,saved,type(saved),saved==nil,alias[{quoted(first)}] or 9,t["after.111"])
print({probes})
local size,total,bytes,checksum=0,0,0,0
for key,value in pairs(t) do
    size=size+1
    total=total+value
    bytes=bytes+#key*value
    checksum=checksum~value
end
print(size,total,bytes,checksum)
""",
        [],
        False,
    )


def frame_edits(r):
    start, new, again = r.sample(BOUNDS, 3)
    return (
        f"""
local function inspect(delta)
    local here=debug.getinfo(1)
    local origin=debug.getinfo(2)
    print(here.currentline,here.name,here.namewhat,origin.name,origin.namewhat)
    local name,x=debug.getlocal(2,1)
    print(name,x,debug.setlocal(2,1,{op(r, "x", "delta")}))
end
local function producer(value,...)
    local function observe() return value end
    inspect({numeral(start)})
    local x=coroutine.yield(observe)
    coroutine.yield(value,x)
    return observe(),value
end
local co=coroutine.create(producer)
local ok,f=coroutine.resume(co,{numeral(start)},1.25,"text")
print(ok,f(),debug.getlocal(co,1,-1))
print(debug.setlocal(co,1,1,{numeral(new)}),f())
print(coroutine.resume(co,17))
print(debug.setupvalue(f,1,{numeral(again)}))
print(debug.getlocal(co,1,1))
print(coroutine.resume(co))
print(f())
""",
        [],
        False,
    )


def digit_captures(r):
    base = r.choice([2, 8, 10, 16, 36])
    pattern = {2: "[01]", 8: "[0-7]", 10: "%d", 16: "%x", 36: "%w"}[base]
    alphabet = "0123456789abcdefghijklmnopqrstuvwxyz"[:base]
    rows = []
    for _ in range(24):
        chars = r.choices(alphabet, k=r.randint(1, 90))
        rows.append("".join(c.upper() if r.getrandbits(1) else c for c in chars))
    return (
        f"""
local s="{",".join(rows)}"
for start,digits,last in s:gmatch("()({pattern}+)()") do
    print(start,tonumber(digits,{base}),last)
end
""",
        [],
        False,
    )


def boolean_storage(r):
    low = r.randint(1, 9)
    values = r.choice(["i%2==0", "true", "false", "i%7~=3"])
    rhs = r.choice(["not v[j]", "true", "false", "j%3==1"])
    return (
        f"""
local n=math.tointeger(arg[1]) or 300
local v={{}}
local s,t=0,0
for i=1,n do v[i]={values} end
for k={low},n do
    if v[k] then
        for j=k,n,k do
            v[j]={rhs}
        end
    else
        v[k]={r.choice(["true", "k%5==2"])}
    end
end
for i,flag in ipairs(v) do
    if flag then s={op(r, "s", "i")} else t=t+1 end
end
print(s,t,#v)
""",
        [str(r.randint(-20, 2500))],
        False,
    )


def recurrence(r):
    seed = r.choice(BOUNDS)
    step = r.randint(1, 9)
    swap = r.choice([False, True])

    def values(n, x):
        return f"{x},{n}" if swap else f"{n},{x}"

    return (
        f"""
local k={numeral(r.choice(BOUNDS))}
local function rec({values("n", "x")})
    if n<{r.randint(0, 4)} then return {op(r, "x", "k")} end
    local y={op(r, "x", "n")}
    local z=rec({values(f"n-{step}", "y")})
    return {op(r, "z", "x")}
end
print(rec({values(str(r.randint(1, 128)), numeral(seed))}))
k=7
print(rec({values("0x8000000000000000", "0")}))
""",
        [],
        False,
    )


def graph_collections(r):
    n = r.randint(3, 11)
    keep = r.sample(range(1, n + 1), r.randint(0, 3))
    lines = [
        "collectgarbage('stop')",
        "local w=setmetatable({},{__mode='v'})",
        "local k=setmetatable({},{__mode='k'})",
        "local keep,rescue,hits={},nil,0",
        "local mt={__gc=function(t)",
        "    hits=hits*19+t.id",
        "    print('release', t.id, w[t.id]==nil, k[t]~=nil)",
        f"    if t.id=={r.randint(1, n)} then rescue=t end",
        "end}",
        "do local pool={}",
    ]
    for i in range(1, n + 1):
        value = f"{{id={i}}}"
        if r.random() < 0.55:
            value = f"setmetatable({value},mt)"
        lines.append(f"pool[{i}]={value}")
    for i in range(1, n + 1):
        lines.append(f"w[{i}]=pool[{i}]")
        if r.random() < 0.6:
            lines.append(f"k[pool[{i}]]=pool[{r.randint(1, n)}]")
        if r.random() < 0.35:
            lines.append(f"pool[{i}].edge=pool[{r.randint(1, n)}]")
        if i in keep:
            lines.append(f"keep[{i}]=pool[{i}]")
    lines.append("end")
    for after in ("keep=nil", "rescue=nil", "rescue=nil", ""):
        lines.extend(
            (
                "collectgarbage()",
                "print(hits," + ",".join(f"w[{i}]~=nil" for i in range(1, n + 1)) + ")",
                after,
            )
        )
    return "\n".join(lines), [], False


def thread_collections(r):
    weak = r.choice(["v", "kv"])
    run = r.choice(["coroutine.resume(co,", "co("])
    ctor = "create" if "resume" in run else "wrap"
    drop = r.choice(
        ["co=nil", "coroutine.close(co)" if ctor == "create" else "", run + "make(4))"]
    )
    return (
        f"""
collectgarbage("stop")
local w=setmetatable({{}},{{__mode="{weak}"}})
local function make(k) local t={{index=k}} w[k]=t return t end
local function check()
    collectgarbage()
    print(w[1]~=nil,w[2]~=nil,w[3]~=nil,w[4]~=nil,w[5]~=nil,w[6]~=nil)
end
local change
local function nested(arg)
    check()
    {r.choice(["arg=nil", ""])}
    local reply=coroutine.yield(make(3))
    check()
    {r.choice(["reply=nil", ""])}
    check()
end
local co=coroutine.{ctor}(function(param)
    local captured=make(2)
    change=function(value) captured=value end
    nested(param)
    check()
end)
local a,b={run}make(1))
check()
{r.choice(["a,b=nil,nil", ""])}
{r.choice(["change(nil)", "change(make(5))", ""])}
check()
{drop}
check()
{r.choice(["change=nil", ""])}
a,b,co=nil,nil,nil
check()
local function test(...)
    w[6]=...
    check()
end
test({{}})
check()
""",
        [],
        False,
    )


def guarded_inputs(r):
    length = r.randint(1, 120)
    text = "".join(f"\\x{r.randrange(256):02x}" for _ in range(length))
    mode = r.choice(["s:byte(k)", "string.byte(s,k)", "s:byte(-k)"])
    access = r.choice(["p.x-p.y", "p.x+p.y", "p.y-p.x"])
    return (
        f"""
local function read(s,k)
    local v={mode}
    if v==nil then return -1 end
    return v+#s
end
local function get(s,k) return {mode} end
local function val(t,i)
    if i<0 then return t[-i] end
    return t[i]
end
local function calc(p)
    if p.x<=p.y then return {access} end
    return p.y
end
local s="{text}"
local t={{10,5,1.25,99}}
local hits=0
setmetatable(t,{{__index=function() hits=hits+1;return 57 end}})
local p=setmetatable({{x=3}},{{__index=function() hits=hits+1;return 5 end}})
for i=-{length + 1},{length + 1} do
    print(get(s,i),read(s,i),select("#",get(s,i)),val(t,i))
end
for _,i in ipairs({{math.mininteger,math.maxinteger}}) do print(get(s,i),read(s,i),val(t,i)) end
print(calc(p),calc({{x=2.5,y=11}}),calc({{x=4,y=3}}),hits)
local old=string.byte
string.byte=function() hits=hits+1; return 0 end
print(read(s,-1),get(s,1),hits)
string.byte=old
""",
        [],
        True,
    )


def sort_moves(r):
    size = r.choice(
        [0, 1, 2, 15, 16, 17, 31, 32, 33, 511, 512, 513, 1025, r.randint(1, 5000)]
    )
    offset = r.randint(1, 9)
    fn = r.choice(["", ",function(x,y) return x<y end", ",function(a,b)return b<a end"])
    return (
        f"""
local n=math.min(5000, math.tointeger(arg[1]) or 30)
local a={{}}
for i=1,n do a[i]={op(r, "i", numeral(r.choice(BOUNDS)))} end
local b=table.move(a,1,#a,1,{{}})
table.move(b,1,#b-{offset},{offset + 1})
table.move(b,{offset + 1},#b,1)
table.sort(b{fn})
local sum=0
for i=1,#a do sum=sum+(a[i]~(b[i]*i)) end
print(#a,#b,sum)
print(table.concat(b,","))
""",
        [str(size)],
        False,
    )


def growable(r):
    chosen = r.choice(["int", "bool", "float"])
    expression = {
        "int": op(r, "i", numeral(r.choice(BOUNDS))),
        "bool": "i%7>1",
        "float": "i*0.5",
    }[chosen]
    extra = {"int": "-i", "bool": "false", "float": "0.25"}[chosen]
    term = {
        "int": "sum=sum+i*v",
        "bool": "if v then sum=sum+i end",
        "float": "sum=sum+i*v",
    }[chosen]
    start = "0.0" if chosen == "float" else "0"
    return (
        f"""
local a={{}}
local alias=a
local n=math.tointeger(arg[1]) or 30
local counts=0
for i=1,n do
    if i%{r.randint(1, 12)}==0 then a[#alias+1]={expression} end
    for j=1,{r.randint(1, 3)} do
        if (i+j)%{r.randint(1, 16)}==0 then table.insert(alias,{extra}) end
    end
    counts=counts+#a
end
local sum={start}
for i,v in ipairs(alias) do {term} end
print(#a,#alias,counts,sum)
""",
        [str(r.choice([0, 1, 16, 17, 1024, r.randint(-50, 1600)]))],
        False,
    )


def inherited(r):
    count = r.randint(5, 45)
    depth = r.randint(1, 21)
    return (
        f"""
local function sum(t,n)
    local total=0
    for i=1,n do total={op(r, "total", "t[i]*t.factor")} end
    return total
end
local function item(t,j) return t[j]+t.offset end
local function write(t,n)
    for i=1,n do t.offset=t.offset+i end
end
local hits=0
local origin={{factor={r.randint(-10, 10)},offset=7}}
for i=1,{count} do origin[i]=i*i end
local t=origin
for i=1,{depth} do
    t=setmetatable({{}},{{__index=t,__newindex=function(t,k,v) hits=hits+1; rawset(t,k,v+3) end}})
end
assert(collectgarbage("count")>0)
print(sum(t,{count}),item(t,2),hits)
write(t,35)
print(t.offset,origin.offset,hits)
origin[{count}]=nil
setmetatable(origin,{{__index=function(t,k) hits=hits+1; return k*17 end}})
print(sum(t,{count}),item(t,{count}),hits)
""",
        [],
        True,
    )


def numeric_guards(r):
    pairs = r.choice(
        ["i*x*y+z", "i*x+z*y", "i*(x+y)+z", "x*i+(y+z)", "x*(i+y)+z", "i*x/(y+2.5)+z"]
    )
    result = r.choice(["s", "s,z", "s,y,x", "s,n"])
    values = [
        numeral(r.choice(BOUNDS)),
        "0",
        "1",
        "0.25",
        "-1.75",
        "9007199254740993",
        "7.0",
    ]
    lines = [
        f"local function f(x,y,z,n) local s=0.0;for i=1,n do s=s+({pairs}) end;return {result} end",
        "local function show(a,b,c) print(a,b,c,math.type(a),math.type(b),math.type(c)) end",
        "assert(collectgarbage('count')>0)",
        "show(f(1.5,0.5,7.0,2))",
    ]
    for _ in range(20):
        x, y, z = r.choices(values, k=3)
        lines.append(f"show(f({x},{y},{z},{r.randint(0, 25)}))")
    return "\n".join(lines), [], True


def slice_numbers(r):
    base = r.randint(2, 36)
    values = [
        b"",
        b" ",
        b"xn",
        b"0x3p4",
        b"22.00",
        b"1e-8",
        b"-7",
        b" +9\t",
        b"42\0",
        b"\xff",
        b"0xbaad",
        b"007",
        b"1.75",
        b"0" * r.randint(0, 210) + b"1",
        str(r.choice(BOUNDS)).encode(),
    ]
    records = b"".join(b"[" + v + b"]" for v in r.choices(values, k=r.randint(1, 29)))
    s = "".join(f"\\x{x:02x}" for x in records)
    return (
        f"""
local s="{s}"
local k=math.tointeger(arg[1]) or 1
local p=s:sub(k):sub(1,-2)
local b=p:byte(k)
print(#p,p,b)
for entry in s:gmatch("%[[^%]]*%]") do
    local key=entry:sub(2,-2)
    local n=tonumber(key,{base})
    local f=math.tointeger(key)
    local c=key:byte(k)
    print(key,n,f,c,n==f,n or 0)
end
""",
        [str(r.choice(list(BOUNDS) + [-4, -2, -1, 0, 1, 2, 3, 4]))],
        False,
    )


def automatic_roots(r):
    return (
        f"""
collectgarbage("{r.choice(("generational", "incremental"))}")
local trace=0
local w=setmetatable({{}},{{__mode="v"}})
local mt={{__gc=function(t)
    trace={op(r, "trace", "t.key")}
    print(t.key,w.x==nil,trace)
end}}
local a=setmetatable({{key={numeral(r.choice(BOUNDS))}}},mt)
w.x=a
local b={{alive=a}}
a=nil
collectgarbage()
print(w.x==b.alive,w.x.key,trace)
b=nil
collectgarbage()
print(w.x==nil,trace)
""",
        [],
        False,
    )


def radix_input(r):
    base = r.randint(2, 36)
    return (
        f"""
local text=arg[1]
if not text then print("absent");return end
local n=tonumber(text,{base})
print(text:upper(),n,math.type(n),(n or -1)%19)
""",
        r.choice(
            [[], [""], ["  -123  "], ["+Z"], ["7Ff"], ["1" * 90], ["-30"], ["00abc"]]
        ),
        False,
    )


def comparison_methods(r):
    library = r.choice(
        ["math", "table", "coroutine", "string", "arg", "io", "utf8", "debug"]
    )
    literal = str(r.randint(-127, 128)) + r.choice(["", ".0"])
    return (
        f"""
local mt={{__eq=function(a,b) return a.x==b.x end,
           __lt=function(a,b) return a.x<b.x end,
           __le=function(a,b) return a.x<=b.x end}}
local x=math.tointeger(arg[1]) or 0
local l=setmetatable({{x=x}},mt)
local r=setmetatable({{x={r.randint(-20, 20)}}},mt)
print(l<r,l>r,l<=r,l>=r,l==r,l~=r)
if l<r then print(l.x) else print(r.x) end
local hits=0
local function equal(a,b) hits=hits+1;return rawequal(b,{library}) end
local function order(a,b)
    print(math.type(a),math.type(b))
    return math.type(a)=="float"
end
local t=setmetatable({{}},{{__eq=equal,__lt=order,__le=order}})
print(t=={library},{library}==t,rawequal({library},t),hits)
print(t<{literal},{literal}<=t,t<={literal},{literal}<t)
""",
        [str(r.randint(-32, 32))],
        False,
    )


def field_joins(r):
    def change():
        field = r.choice(("x", "y", "z"))
        table = r.choice(("t", "alias"))
        term = op(
            r, r.choice(("alias.y", "t.x", "t.z")), r.choice(("i", "t.x", "alias.y"))
        )
        return f"{table}.{field}={term}"

    return (
        f"""
local t={{x={numeral(r.choice(BOUNDS))},y=3,z=6}}
local alias=t
local n=math.tointeger(arg[1]) or 4
local s=0
for i=1,n do
    if i%{r.randint(2, 5)}==0 then
        {change()}
        if (t.x & 1)==1 then {change()} else {change()} end
    elseif t.y<{r.randint(0, 50)} then
        {change()}
    else
        {change()}
        if alias.y%2==1 then {change()} end
    end
    s=s+t.x+alias.y-t.z
end
print(t.x,t.y,t.z,s)
""",
        [str(r.randint(-8, 180))],
        False,
    )


def rebind_records(r):
    return (
        f"""
local a={{x={numeral(r.choice(BOUNDS))},y=-1}}
local b={{x=7,y={numeral(r.choice(BOUNDS))}}}
local originalA,originalB=a,b
local n=math.tointeger(arg[1]) or 7
for i=1,n do
    local prevA,prevB=a,b
    a={{x={op(r, "prevB.y", "prevA.x")}, y=prevA.y+i}}
    b={{x={op(r, "prevB.x", "a.y")}, y={op(r, "prevA.y", "prevB.y")}}}
end
print(a.x,b.y,b.x,a.y,originalA.x,originalB.y)
""",
        [str(r.randint(-3, 400))],
        False,
    )


def vector_loop(r):
    return (
        f"""
local mt={{}}
local function vec(x,y) return setmetatable({{x=x,y=y}},mt) end
function mt.__add(p,q) return vec({op(r, "p.x", "q.x")}, p.y+q.y) end
function mt.__len(p) return {op(r, "p.x", "p.y")} end
local p=vec(3,{numeral(r.choice(BOUNDS))})
local first=p
local total=0
for i=1,math.tointeger(arg[1]) or 30 do
    local q=vec(i,i+1)
    p=p+q
    total=total+#p
end
print(first.x,first.y,p.x,p.y,total)
""",
        [str(r.randint(-5, 150))],
        False,
    )


def script_errors(r):
    label = r.choice(("@path/src/error.lua", "=err", "failure", "x" * 75))
    snippet = r.choice(("local x =", "return !", "if then", "local m ={1,,3}"))
    return (
        f"""
local compile=load
local source={snippet!r}
print(compile(source,{label!r}))
print(pcall(compile,source))
print(compile(source,'other','b'))
""",
        [],
        False,
    )


GENERATORS = [
    flow,
    sequence,
    captured,
    meta,
    schedule,
    mixed,
    floating,
    protected,
    ordinary,
    strings,
    iterators,
    lifetimes,
    scripts,
    conditional,
    aliasing,
    byte_scanner,
    fused,
    field_history,
    deferred_stores,
    classes,
    unicode_points,
    finalizers,
    radix_input,
    comparison_methods,
    field_joins,
    rebind_records,
    vector_loop,
    script_errors,
    explicit_resume,
    graph_collections,
    automatic_roots,
    recurrence,
    boolean_storage,
    row_storage,
    pattern_sequences,
    digit_captures,
    overlapping_repeats,
    dictionaries,
    frame_edits,
    substitutions,
    searches,
    neighbors,
    borrowed_matches,
    thread_collections,
    guarded_inputs,
    sort_moves,
    growable,
    slice_numbers,
    inherited,
    numeric_guards,
]


def code(index):
    r = random.Random(155001 + index)
    fn = GENERATORS[index % len(GENERATORS)]
    source, argv, dynamic = fn(r)
    return fn.__name__, source, argv, dynamic


def run_case(index, options):
    name, source, args, dynamic = code(index)
    env = {**os.environ, "FTLC_VERIFY_IR": "1"}
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "generated.lua"
        src.write_text(source)
        try:
            reference = subprocess.run(
                [REF, src, *args], env=env, capture_output=True, timeout=15, check=True
            )
            for opt in options.opts:
                for flags in (
                    [[]]
                    if dynamic
                    else [["--no-runtime"], ["--compat"]]
                    if options.both
                    else [["--no-runtime"]]
                ):
                    if name in ("scripts", "conditional", "script_errors"):
                        flags = [*flags, "--bundle-loads"]
                    flags = ["--target=" + options.target, "-" + opt, *flags, src]
                    runner = ROOT / "flua"
                    command = [runner, "run", *flags, "--", *args]
                    if options.target.endswith("-linux") and options.target != HOST:
                        var = IMAGE_VARIABLES[options.target]
                        image = os.environ.get(var)
                        if not image:
                            raise ValueError("set " + var + " for " + options.target)
                        command = [
                            runner,
                            "run",
                            "--docker-image",
                            image,
                            *flags,
                            "--",
                            *args,
                        ]
                    if options.target == "x64-windows":
                        exe = Path(tmp) / "case.exe"
                        subprocess.run(
                            [runner, *flags, "-o", exe],
                            env=env,
                            capture_output=True,
                            timeout=40,
                            check=True,
                        )
                        tool = os.environ.get("FLUA_WINDOWS_RUNNER")
                        if not tool:
                            raise ValueError("set FLUA_WINDOWS_RUNNER")
                        command = [tool, exe, *args]
                    result = subprocess.run(
                        command, env=env, capture_output=True, timeout=45, check=False
                    )
                    if result.returncode or result.stdout != reference.stdout:
                        raise AssertionError(
                            (
                                opt,
                                flags,
                                result.returncode,
                                reference.stdout[:300],
                                result.stdout[:300],
                                result.stderr[:400],
                            )
                        )
        except (
            AssertionError,
            subprocess.CalledProcessError,
            subprocess.TimeoutExpired,
        ) as exc:
            return (index, name, args, str(exc), getattr(exc, "stderr", None))
    return None


def main():
    p = argparse.ArgumentParser(
        description=(
            "Repeatable semantic comparisons with Lua 5.5.1.\n"
            "\n"
            "Run python3 tests/generated.py --cases 120 or select one case by adding\n"
            "--start N --cases 1. Nothing from the generated program is executed by\n"
            "the compiler itself. Set FLUA_REFERENCE to use an independent interpreter.\n"
        )
    )
    p.add_argument("--cases", type=int, default=45)
    p.add_argument("--jobs", type=int, default=2)
    p.add_argument("--start", type=int, default=0)
    p.add_argument(
        "--family",
        action="append",
        choices=[f.__name__ for f in GENERATORS],
        help="select a generator, repeat to test several families",
    )
    p.add_argument("--target", choices=TARGETS, default=HOST)
    p.add_argument(
        "--opts", nargs="+", choices=["O0", "Os", "O3"], default=["O0", "O3"]
    )
    p.add_argument(
        "--both",
        action="store_true",
        help="also force the full runtime for each direct program",
    )
    p.add_argument("--show", type=int, help="print the generated case with this index")
    options = p.parse_args()
    if options.show is not None:
        print(code(options.show)[1])
        return
    if options.cases < 1 or options.jobs < 1:
        p.error("choose a positive job count and case count")
    indices = []
    index = options.start
    while len(indices) < options.cases:
        if (
            not options.family
            or GENERATORS[index % len(GENERATORS)].__name__ in options.family
        ):
            indices.append(index)
        index += 1
    errors = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=options.jobs) as pool:
        for error in pool.map(
            lambda n: run_case(n, options),
            indices,
        ):
            if error:
                if len(errors) < 15:
                    print(error, flush=True)
                errors.append(error)
    print(
        options.cases - len(errors),
        "of",
        options.cases,
        "programs matched Lua across",
        *options.opts,
        options.target,
    )
    if errors:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
