import argparse
import re
from pathlib import Path

from build_support import depfile

ROOT = Path(__file__).resolve().parents[1]
LUA = ROOT / "vendor/lua"
seen = set()

OPTIONAL = {
    "lcorolib.c": "coroutine",
    "ldblib.c": "debug",
    "liolib.c": "io",
    "lmathlib.c": "math",
    "loadlib.c": "package",
    "loslib.c": "os",
    "ltablib.c": "table",
    "lutf8lib.c": "utf8",
}


REGISTRATIONS = {
    "lbaselib.c": ("base", "base_funcs"),
    "lstrlib.c": ("string", "strlib"),
    "lmathlib.c": ("math", "mathlib"),
    "ltablib.c": ("table", "tab_funcs"),
    "lcorolib.c": ("coroutine", "co_funcs"),
    "lutf8lib.c": ("utf8", "funcs"),
    "loslib.c": ("os", "syslib"),
}
fields = set()


def registrations(name, src):
    lib, table = REGISTRATIONS[name]
    category = "GLOBAL" if lib == "base" else "FIELD"
    start = src.index(f"static const luaL_Reg {table}[] = {{")
    stop = src.index("\n};", start)
    guard = f"!defined(FLUA_SELECT_LIBS) || defined(FLUA_ALL_{lib})"

    def conditional(m):
        key, function = m.groups()
        fields.add(key)
        if function == "NULL":
            return m.group()
        return f"#if {guard} || defined(FLUA_{category}_{key})\n{m.group()}\n#endif"

    section, count = re.subn(
        r'^  \{"(\w+)",\s+(\w+)\},', conditional, src[start:stop], flags=re.MULTILINE
    )
    if not count or count != src[start:stop].count('  {"'):
        raise ValueError(f"unrecognized Lua library entry in {table}")
    src = src[:start] + section + src[stop:]
    if lib == "math":
        src = replace_once(
            src,
            "  setrandfunc(L);",
            f"#if {guard} || defined(FLUA_FIELD_random) || defined(FLUA_FIELD_randomseed)\n"
            "  setrandfunc(L);\n#endif",
        )
    return src


def guarded(lib, body, fallback=""):
    guard = f"!defined(FLUA_SELECT_LIBS) || defined(FLUA_USE_{lib})"
    return f"#if {guard}\n{body}\n#else\n{fallback}\n#endif\n"


def replace_once(text, before, after):
    if text.count(before) != 1:
        raise ValueError("unexpected Lua source at " + before)
    return text.replace(before, after)


def split_vm(src):
    prefix, body = src.split("void luaV_execute (lua_State *L, CallInfo *ci) {")
    cases = re.split(r"^      vmcase\(OP_(\w+)\) ", body, flags=re.MULTILINE)
    names = re.findall(
        r"^OP_(\w+)[,\s/]", (LUA / "lopcodes.h").read_text(), re.MULTILINE
    )
    if cases[1::2] != names:
        raise ValueError("opcode definitions and VM cases disagree")
    dynamic = replace_once(
        body,
        "  cl = ci_func(ci);",
        "  cl = ci_func(ci);\n  if (cl->p->flua_id >= 0) return -1;",
    )
    dynamic = replace_once(dynamic, "return;  /* end this frame */", "return -2;")
    pieces = [
        prefix,
        "#ifdef FLUA_COMPAT\nstatic int flua_run_loaded(lua_State* L, CallInfo* ci) {"
        + dynamic
        + "\n#endif\n",
        """
#ifndef FLUA_SELECT_LIBS
static __attribute__((noinline, cold)) int flua_traceop(lua_State *L, CallInfo *ci, int ip, int mask) {
    const Proto *p = ci_func(ci)->p;
    if (!ip && isvararg(p)) return mask;
    return luaG_traceexec(L, p->code + ip);
}
#endif
""",
    ]
    for name, code in zip(cases[1::2], cases[2::2]):
        if name == "NEWTABLE":
            code = replace_once(
                code,
                "if (b != 0 || c != 0)\n          luaH_resize(L, t, c, b);",
                """if (c != 0)
          luaH_resize(L, t, c, b);
        else if (b != 0)
          setnodevector(L, t, b);""",
            )
        if name == "EXTRAARG":
            continue
        if name == "RETURN1":
            code = code.split("       ret:")[0] + "        goto ret;\n      }\n"
        if name in ("TFORPREP", "TFORCALL"):
            code = code.split("i = *(pc++);")[0] + "vmbreak;\n      }\n"
            if name == "TFORCALL":
                code = replace_once(code, "l_tforcall: {", "")
        if name == "TFORLOOP":
            code = replace_once(code, "l_tforloop: {", "{")
        code = code.replace("goto startfunc;", "return -1;")
        code = code.replace(
            "goto ret;", "return (ci->callstatus & CIST_FRESH) ? -2 : -1;"
        )
        code = code.replace("vmbreak;", "return (int)(pc - start);")
        if "goto " in code:
            raise ValueError("unresolved control flow in " + name)
        iterator = name in ("TFORCALL", "TFORLOOP")
        trace_arg = ", int trace" if iterator else ""
        trace_test = "trace && " if iterator else ""
        pieces.append(
            f"""
#ifdef FLUA_OP_{name}
int flua_op_{name}(lua_State *L, CallInfo *ci, Instruction i, int ip{trace_arg}) {{
#ifdef FLUA_SELECT_LIBS
    int trap = 0;
#else
    int trap = L->hookmask;
    if ({trace_test}l_unlikely(trap))
        trap = flua_traceop(L, ci, ip, trap);
#endif
    LClosure *cl = ci_func(ci);
    TValue *k = cl->p->k;
    const Instruction *start = cl->p->code;
    const Instruction *pc = start + ip + 1;
    StkId base = ci->func.p + 1;
    (void)base; (void)k; (void)trap;
{code}
}}
#endif
"""
        )
    return "\n".join(pieces)


def internal_aliases(body):
    return "#define resetCI flua_test_resetCI\n" + body + "\n#undef resetCI\n"


def native_dumps(name, src):
    if name == "lobject.h":
        src = replace_once(
            src,
            "} TString;",
            """#ifdef FLUA_NATIVE_DUMP
  int flua_dump_id;
#endif
} TString;""",
        )
    if name == "lstring.c":
        src = replace_once(
            src,
            "    ne.ts->ud = ud;",
            """    ne.ts->ud = ud;
#ifdef FLUA_NATIVE_DUMP
    ne.ts->flua_dump_id = -1;
#endif""",
        )
    if name == "lstrlib.c":
        src = replace_once(
            src,
            "struct str_Writer {",
            """struct str_Writer {
#ifdef FLUA_NATIVE_DUMP
  int native_id;
#endif""",
        )
        src = replace_once(
            src,
            "    luaL_buffinit(L, &state->B);",
            """    luaL_buffinit(L, &state->B);
#ifdef FLUA_NATIVE_DUMP
    if (state->native_id >= 0)
      (void)luaL_prepbuffsize(&state->B, LUAL_BUFFERSIZE + 1);
#endif""",
        )
        src = replace_once(
            src,
            "    luaL_pushresult(&state->B);",
            """    luaL_pushresult(&state->B);
#ifdef FLUA_NATIVE_DUMP
    if (state->native_id >= 0) {
      TString *dump = tsvalue(s2v(L->top.p - 1));
      if (dump->shrlen == LSTRMEM) dump->flua_dump_id = state->native_id;
    }
#endif""",
        )
        src = replace_once(
            src,
            "  lua_dump(L, writer, &state, strip);",
            """#ifdef FLUA_NATIVE_DUMP
  state.native_id = clLvalue(s2v(L->top.p - 1))->p->flua_id;
#endif
  lua_dump(L, writer, &state, strip);""",
        )
    if name == "lbaselib.c":
        entry = "static int luaB_load (lua_State *L) {"
        src = replace_once(
            src,
            entry,
            """#ifdef FLUA_NATIVE_DUMP
static int load_native(lua_State*,const char*,size_t,int);
#endif
"""
            + entry,
        )
        load = "    status = luaL_loadbufferx(L, s, l, chunkname, mode);"
        src = replace_once(
            src,
            load,
            """#ifdef FLUA_NATIVE_DUMP
    TString *dump = tsvalue(s2v(L->ci->func.p + 1));
    if (dump->shrlen == LSTRMEM && dump->flua_dump_id >= 0) {
      if (mode && !strchr(mode, 'b')) {
        lua_pushfstring(L, "attempt to load a binary chunk (mode is '%s')", mode);
        status = LUA_ERRSYNTAX;
      }
      else status = load_native(L, s, l, dump->flua_dump_id);
    }
    else
#endif
"""
            + load,
        )
    return src


def sort_library(src):
    start = src.index("#define geti(L,idt,idx)")
    end = src.index("\n", src.index("#define seti(L,idt,idx)", start))
    access = (ROOT / "runtime/sort.c").read_text()
    src = src[:start] + access + src[end:]
    start = src.index("static int sort_comp (")
    end = src.index("\n}", start) + 2
    src = src[:start] + src[end:]
    start = src.index("static void set2 (")
    end = src.index("static int sort (", start)
    body = src[start:end]
    body = re.sub(r"\b(get|set)i\(L, 1, ", r"flua_sort_\1(L, ", body)
    body = body.replace("lua_pop(L, ", "flua_sort_pop(L, ")
    return src[:start] + body + src[end:]


def string_library(src):
    start = src.index("    while (n-- > 1) {", src.index("static int str_rep ("))
    end = src.index("    luaL_pushresultsize(&b, totallen);", start)
    src = (
        src[:start]
        + """    if (len == 1 && lsep == 0)
      memset(p, *s, totallen);
    else {
      memcpy(p, s, len);
      if (n > 1 && lsep) memcpy(p + len, sep, lsep);
      size_t filled = len + lsep;
      while (filled < totallen) {
        size_t amount = totallen - filled;
        if (amount > filled) amount = filled;
        memcpy(p + filled, p, amount);
        filled += amount;
      }
    }
"""
        + src[end:]
    )
    start = src.index("static const char *max_expand (")
    end = src.index("static const char *start_capture (", start)
    return src[:start] + (ROOT / "runtime/pattern.c").read_text() + src[end:]


def expand(name):
    if (
        name in seen
        or name
        in (
            "lua.c",
            "luac.c",
            "ljumptab.h",
        )
        or (not INTERNAL and name in ("ltests.c", "ltests.h"))
    ):
        return ""
    seen.add(name)
    s = native_dumps(name, (LUA / name).read_text())
    if INTERNAL and name == "ltests.c":
        s = internal_aliases(s)
    if INTERNAL and name == "lua.h":
        s = replace_once(s, "#include LUA_USER_H", '#include "ltests.h"')
    if name in REGISTRATIONS:
        s = registrations(name, s)
    if name == "lauxlib.c":
        entry = "LUALIB_API int luaL_loadfilex (lua_State *L, const char *filename,"
        s = replace_once(
            s,
            entry,
            """#ifdef FLUA_SCRIPTS
static int flua_embedded(lua_State*, const char*, const char*, size_t, const char*);
#endif
"""
            + entry,
        )
        s = replace_once(
            s,
            "  LoadF lf;",
            """#ifdef FLUA_SCRIPTS
  if (filename) {
    int result=flua_embedded(L,filename,NULL,0,mode);
    if(result>=0) return result;
  }
#endif
  LoadF lf;""",
        )
        s = replace_once(
            s,
            "  LoadS ls;",
            """#ifdef FLUA_SCRIPTS
  if (buff && (!size || buff[0]!=LUA_SIGNATURE[0])) {
    int result=flua_embedded(L,name,buff,size,mode);
    if(result>=0) return result;
  }
#endif
  LoadS ls;""",
        )
    if name == "ltablib.c":
        s = sort_library(s)
    if name == "lstrlib.c":
        s = string_library(s)
    if name == "ldo.c":
        s = replace_once(
            s,
            "static void f_parser (lua_State *L, void *ud) {",
            "#ifndef FLUA_COMPAT\nstatic int flua_startup;\n#endif\nstatic void f_parser (lua_State *L, void *ud) {",
        )
        left = s.index("  if (c == LUA_SIGNATURE[0]) {")
        right = s.index("  L->top.p = restorestack(L, otop);", left)
        s = (
            s[:left]
            + "#ifdef FLUA_COMPAT\n"
            + s[left:right]
            + "#else\n"
            + """  if (!flua_startup || c != LUA_SIGNATURE[0]) {
    lua_pushliteral(L, "FLua AOT does not support loading new chunks at runtime");
    luaD_throw(L, LUA_ERRSYNTAX);
  }
  flua_startup = 0;
  checkmode(L, mode, "binary");
  cl = luaU_undump(L, p->z, anchor, p->name, 0);
#endif
"""
            + s[right:]
        )
    if name == "linit.c":
        for lib in OPTIONAL.values():
            entry = next(
                line for line in s.splitlines() if "luaopen_" + lib + "}" in line
            )
            disabled = entry.replace("luaopen_" + lib, "NULL")
            s = replace_once(s, entry, guarded(lib, entry, disabled))
        s = replace_once(
            s,
            "    if (load & mask)",
            "    if (!lib->func) continue;\n    if (load & mask)",
        )
    if name == "lvm.c":
        s = split_vm(s)
    if name == "lobject.h":
        s = replace_once(s, "  int sizecode;", "  int flua_id;\n  int sizecode;")
    if name == "lfunc.c":
        s = replace_once(
            s, "  f->numparams = 0;", "  f->flua_id = -1;\n  f->numparams = 0;"
        )
    expanded = re.sub(
        r'^[ \t]*#include "([^"]+)"', lambda m: expand(m[1]), s, flags=re.MULTILINE
    )
    return guarded(OPTIONAL[name], expanded) if name in OPTIONAL else expanded


if __name__ == "__main__":
    parser = argparse.ArgumentParser(
        description=(
            "Build one fixed target runtime from Lua 5.5.1. Never reads a user program.\n"
            "\n"
            "Split upstream lvm.c's operation bodies into independent helper functions.\n"
            "The compiler supplies constant operands, branches and continuation points "
            "in IR.\n"
            "Keep the rest of Lua intact, including its GC barriers and yield "
            "conventions.\n"
        )
    )
    parser.add_argument("--internal", action="store_true")
    parser.add_argument("output", type=Path)
    parser.add_argument("deps", type=Path)
    opts = parser.parse_args()
    INTERNAL = opts.internal
    OUT = opts.output.parent
    content = "#define MAKE_LIB\n#define LUA_USE_JUMPTABLE 0\n"
    content += (
        "#ifdef __wasi__\n#define l_system(cmd) ((cmd) == NULL ? 0 : -1)\n#endif\n"
    )
    if INTERNAL:
        include = '#include "ltests.c"'
        host = replace_once(
            (LUA / "onelua.c").read_text(), include, internal_aliases(include)
        )
        (OUT / "lua-internal-host.c").write_text(host)
        content += '#define LUA_USER_H "ltests.h"\n'
    content += expand("onelua.c")
    if not INTERNAL:
        (OUT / "library-fields.inc").write_text(
            "".join(f'    "{key}",\n' for key in sorted(fields))
        )
    content += "\n" + (ROOT / "runtime/aot.c").read_text()
    opts.output.write_text(content)
    depfile(opts.deps, opts.output, [LUA / name for name in seen | {"lopcodes.h"}])
