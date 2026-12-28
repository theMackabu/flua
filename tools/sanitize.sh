#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
native=$(python3 tools/flua_targets.py)
if [[ "$native" != *-linux ]]; then echo "The sanitized host build requires Linux." >&2; exit 2; fi
if [[ $# == 0 ]]; then set -- "$native"; fi
build="${FLUA_BUILD_DIR:-$PWD/build}"
cc="${CC:-clang}"
cxx="${CXX:-clang++}"
work=$(mktemp -d "${TMPDIR:-/tmp}/flua-sanitizers.XXXXXXXX")
cleanup() {
  rm -f "$work/compiler" "$work/frontend.o" "$work/yyjson.o" "$work/unity.o" "$work/program" "$work/helpers" "$work/lines"
  rmdir "$work"
}
trap cleanup EXIT
"$cc" -std=c17 -O1 -gline-tables-only -fno-omit-frame-pointer -fsigned-char \
  -fsanitize=address,undefined -fno-sanitize-recover=all tests/native_helpers.c -lm -o "$work/helpers"
ASAN_OPTIONS="detect_leaks=1:detect_stack_use_after_return=1" "$work/helpers" "$work/lines"
if [[ $# == 1 && "$1" == "--helpers" ]]; then exit 0; fi
if [[ ! -r "$build/ftlc-source" || ! -f "$build/ftlc-unity.inc" || ! -f "$build/lua-runtime.c" ]]; then
  echo "Build FLua with Meson first." >&2
  exit 2
fi
read -r ftlc <"$build/ftlc-source"
read -r yyjson <"$build/yyjson-source"
src="$ftlc/src"
if [[ ! -f "$src/unity.cpp" ]]; then
  echo "Missing FTLC sources in $src. Reconfigure Meson with -Dftlc_source." >&2
  exit 2
fi
ulimit -s 65536
export ASAN_OPTIONS="detect_leaks=0:detect_stack_use_after_return=0${ASAN_OPTIONS:+:$ASAN_OPTIONS}"
export UBSAN_OPTIONS="print_stacktrace=1${UBSAN_OPTIONS:+:$UBSAN_OPTIONS}"
export FTLC_NOCACHE=1 FTLC_VERIFY_IR=1
common=(-O0 -gline-tables-only -w -fsigned-char -fno-omit-frame-pointer
        -DFTLC_SYSTEM_MALLOC=1 -D_GLIBCXX_ASSERTIONS
        "-fsanitize=address,undefined" -fno-sanitize-recover=all
        -I"$src" -I"$build" -Iinclude -Ivendor/lua -I"$yyjson"
        -DYYJSON_DISABLE_WRITER=1 -DYYJSON_DISABLE_UTILS=1
        -DYYJSON_DISABLE_FAST_FP_CONV=1 -DYYJSON_DISABLE_NON_STANDARD=1)
"$cc" -std=c23 "${common[@]}" -c "$yyjson/yyjson.c" -o "$work/yyjson.o"
"$cc" -std=c23 "${common[@]}" -c src/frontend/unity.c -o "$work/frontend.o"
cases=(tests/proofs/*.lua tests/mixed/*.lua tests/compat/*.lua tests/*.lua tests/fixtures/*.lua
       tests/fixtures/streams/*.lua tools/workloads/*.lua)
for target; do
  flags=$(python3 tools/flua_targets.py --defines "$target")
  read -r -a flua_target_defs <<< "$flags"
  if [[ ! -r "$build/meson/ftlc/$target/libimage.bin" ]]; then
    echo "Build the $target backend with Meson first" >&2
    exit 2
  fi
  echo "Building the instrumented driver for $target"
  "$cxx" -std=c++23 -Wno-c++11-narrowing "${common[@]}" "${flua_target_defs[@]}" \
    --embed-dir="$build" -I"$build/meson/ftlc/$target" -c src/unity.cpp -o "$work/unity.o"
  "$cxx" "${common[@]}" "$work/frontend.o" "$work/yyjson.o" "$work/unity.o" -o "$work/compiler"
  count=0
  for f in "${cases[@]}" vendor/lua/testes/*.lua; do
    "$work/compiler" "$f" --report-json >/dev/null
    count=$((count+1))
  done
  echo "$target analyzed $count files"
  count=0
  for f in "${cases[@]}" tests/fixtures/modules/main.lua tests/fixtures/loads/main.lua tests/fixtures/cmodule/main.lua; do
    options=(--profile)
    case "$f" in
      tests/fixtures/modules/main.lua) options+=(--bundle);;
      tests/fixtures/loads/main.lua|tests/compat/*.lua) options+=(--bundle-loads);;
      tests/fixtures/cmodule/main.lua) options+=(--c-module=native.calc=tests/fixtures/cmodule/calc.c);;
    esac
    for opt in 0 3; do
      if ! "$work/compiler" "$f" -o "$work/program" "-O$opt" "${options[@]}"; then
        echo "Failed $target -O$opt $f" >&2
        exit 1
      fi
      count=$((count+1))
    done
  done
  echo "$target passed $count instrumented builds"
  "$work/compiler" tests/fixtures/fib.lua --size-report >/dev/null
  "$work/compiler" tests/compat/embedded.lua --size-report --compat --bundle-loads >/dev/null
done
