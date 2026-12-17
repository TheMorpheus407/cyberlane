#!/usr/bin/env bash
# How native/third_party/lua and native/third_party/musl-math were made, so that it can be done again and checked.
# usage: native/third_party/vendor.sh <lua checkout at be908a7> <emscripten 3.1.50 musl directory (system/lib/libc/musl)>
#   Lua:  gh api repos/lua/lua/tarball/be908a7d4d8130264ad67c5789169769f824c5d1 (the commit of wasmoon 1.16.0's submodule)
#   musl: the files listed below from emscripten-core/emscripten at tag 3.1.50, system/lib/libc/musl (musl 1.2.4)
set -euo pipefail
LUA=$1; MUSL=$2
HERE=$(cd "$(dirname "$0")" && pwd)

# ---- Lua: every source wasmoon compiles (its build takes *.c except lua.c and luac.c; ltests.c is empty without
# LUA_DEBUG and left out), unchanged except for the three lines appended to luaconf.h below.
rm -rf "$HERE/lua" && mkdir -p "$HERE/lua"
for f in "$LUA"/*.c "$LUA"/*.h; do
  case "$(basename "$f")" in lua.c|onelua.c|ltests.c|ltests.h) continue;; esac
  cp "$f" "$HERE/lua/"
done
sed -n '/^\* Copyright (C) 1994-/,/SOFTWARE\./p' "$LUA/lua.h" | sed 's/^\* \{0,1\}//' > "$HERE/lua/LICENSE"
# The one change: before luaconf.h's include guard closes, native/third_party/cl/cl_luaconf.h is included (the hash
# seed, the math library; CL_LUACONF is defined by native/third_party/CMakeLists.txt).
python3 - "$HERE/lua/luaconf.h" <<'PY'
import sys
p = sys.argv[1]
s = open(p).read()
marker = "\n#endif\n\n"
tail = s.rfind("#endif")
patch = ("/* port-host: the settings that make this Lua behave as the WebAssembly build the scripts were written against\n"
         "   (native/third_party/README.md): the string hash seed and the math library. */\n"
         "#if defined(CL_LUACONF)\n#include \"cl_luaconf.h\"\n#endif\n\n")
s = s[:tail] + patch + s[tail:]
open(p, "w").write(s)
PY

# ---- musl's double functions that Lua calls through l_mathop and that are not exact in every C library, with the
# helpers they need. Every global name gets the prefix cl_musl_ so that nothing meets the system's libm.
rm -rf "$HERE/musl-math" && mkdir -p "$HERE/musl-math"
FILES="sin.c cos.c tan.c asin.c acos.c atan.c atan2.c exp.c exp_data.c exp_data.h log.c log_data.c log_data.h log2.c log2_data.c
log2_data.h log10.c pow.c pow_data.c pow_data.h __sin.c __cos.c __tan.c __rem_pio2.c __rem_pio2_large.c __math_divzero.c
__math_invalid.c __math_oflow.c __math_uflow.c __math_xflow.c"
NAMES="sin cos tan asin acos atan atan2 exp log log2 log10 pow __sin __cos __tan __rem_pio2 __rem_pio2_large __exp_data
__log_data __log2_data __pow_log_data __math_divzero __math_invalid __math_oflow __math_uflow __math_xflow"
SED=()
for n in $NAMES; do SED+=(-e "s/\\b$n\\b/cl_musl_$n/g"); done
for f in $FILES; do
  sed "${SED[@]}" "$MUSL/src/math/$f" > "$HERE/musl-math/$f"
done
cp "$MUSL/COPYRIGHT" "$HERE/musl-math/COPYRIGHT"
echo "vendored: $(ls "$HERE/lua" | wc -l) files of Lua, $(ls "$HERE/musl-math" | wc -l) of musl"
