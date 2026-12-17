#!/usr/bin/env bash
# Checks one file of native/ alone, in seconds: prints the one line `ok`, or the errors.
# usage: port/check.sh <target file>          e.g. port/check.sh native/sim/world/grid.cpp
#
# What is checked, by the kind of file:
#   every file      the rules of port/guide.md that a pattern can see (no integer types, no raw pointers, no
#                   standard containers, ...), that every record names all its fields in CL_FIELDS, the format (clang-format), the compile with the flags of
#                   native/cmake/flags.txt (warnings are errors), and the static analysis (clang-tidy, native/.clang-tidy)
#   x.h             compiles as the only include of an otherwise empty file, twice in a row
#   x.cpp           compiles to an object
#   x.test.cpp      compiles, is linked with its module, the modules below it and the test support of its
#                   directory, and runs; every test in it must pass, and the tests it runs must be those Node runs
#                   from the original, by name and in order (port/oracle/testnames/, written by testnames.ts)
#
# Exit code: 0 `ok` · 1 the file fails a check (the errors are printed) · 2 wrong usage or a missing tool ·
#   3 `blocked: ...` the file itself passed, but its test cannot be linked or another file it needs does not
#   compile yet (run it again when those files exist).
#
# Everything a run writes goes to a directory of its own, removed at the end. Objects of unchanged files come from
# a cache shared by all runs on the machine (keyed by compiler, flags, the file and all headers), so that a test
# links its whole module without compiling it again. Any number of checks may be started at once: each waits for one
# of a fixed number of slots (default half of the processors: the machine is shared), so the machine is never overloaded.
# Measured on a machine with 24 threads that was already under load 18 from other work: 294 checks started at once
# all ended `ok` after 20 s, with 12 slots as with 18.
#
# Environment:
#   CL_CHECK_REMOTE=<host>   copy native/, content/, the tables below art/ (*_table.json, tiers.json: the layout's tests read them), the TypeScript sources below packages/ (three tests of the core read
#                            them, base::repoPath) and this script to the host and check there (for a workstation
#                            that compiles nothing; the copy is <build root>/cyberlane-check/<key> there)
#   CL_CHECK_SLOTS=<n>       checks that compile at the same time on this machine
#   CL_CHECK_JOBS=<n>        compilers one check may run at once while it builds the objects of a test (default 4)
#   CL_CHECK_TIDY=0          skip clang-tidy (the check then takes about a third of the time; not for a final verdict)
#   CL_CHECK_TIMEOUT=<s>     limit for running a test (default 300)
#   CL_CHECK_CACHE=<dir>     the object cache (default ~/.cache/cyberlane-port)
#   CL_CHECK_CXX=<compiler>  (default clang++)
#   CL_CHECK_LIST=1          when a test cannot be linked: print the files that do not compile and every missing function
#   CL_CHECK_KEEP=<path>     copy the linked test there (on the machine that checks), to run it under a debugger
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
[ $# -eq 1 ] || { echo "usage: port/check.sh <target file below native/>" >&2; exit 2; }
TARGET=$(realpath -m --relative-to="$ROOT" "$1" 2>/dev/null || echo "$1")
case "$TARGET" in native/*.h|native/*.cpp) ;; *) echo "not a .h or .cpp file below native/: $1" >&2; exit 2;; esac
[ -f "$ROOT/$TARGET" ] || { echo "$TARGET does not exist" >&2; exit 1; }

# ---- in a sandboxed copy ----------------------------------------------------------------------------------------------
# A copy of the tree inside a sandbox that cannot reach the machine with the compiler has .port-run/ask: the request
# is handed to the process that made the copy, which runs this script from outside (CL_CHECK_DIRECT=1) and answers.
if [ -f "$ROOT/.port-run/ask" ] && [ -z "${CL_CHECK_DIRECT:-}" ]; then
  ID="$$.$RANDOM"
  echo "$TARGET" > "$ROOT/.port-run/request.$ID.tmp" && mv "$ROOT/.port-run/request.$ID.tmp" "$ROOT/.port-run/request.$ID" || { echo "cannot ask for the check" >&2; exit 2; }
  for _ in $(seq 1 2400); do
    if [ -f "$ROOT/.port-run/reply.$ID.rc" ]; then cat "$ROOT/.port-run/reply.$ID"; exit "$(cat "$ROOT/.port-run/reply.$ID.rc")"; fi
    sleep 0.5
  done
  echo "the check did not answer within twenty minutes" >&2; exit 2
fi

# ---- on another machine ---------------------------------------------------------------------------------------------
if [ -n "${CL_CHECK_REMOTE:-}" ]; then
  # One copy per checkout on the host, so that checks from different worktrees and copies do not meet.
  KEY=$(printf '%s:%s' "$(hostname)" "$ROOT" | sha1sum | cut -c1-12)
  DEST="${CYBERLANE_BUILD_ROOT:-cyberlane-build}/cyberlane-check/$KEY"
  # One connection for the whole check (many checks run at once, and the host refuses connections that come too
  # fast): opened with up to six tries, shared by every ssh and rsync below, closed at the end.
  CM=$(mktemp -u "${TMPDIR:-/tmp}/cl-ssh.XXXXXX")
  SSH="ssh -o BatchMode=yes -o ControlPath=$CM"
  for try in 1 2 3 4 5 6; do
    ssh -o BatchMode=yes -o ControlMaster=yes -o ControlPath="$CM" -o ControlPersist=1800 -fN "$CL_CHECK_REMOTE" 2>/dev/null && break
    [ "$try" = 6 ] && { echo "cannot reach $CL_CHECK_REMOTE" >&2; exit 2; }
    sleep $(( RANDOM % 5 + try ))
  done
  trap '$SSH -O exit "$CL_CHECK_REMOTE" 2>/dev/null' EXIT
  $SSH "$CL_CHECK_REMOTE" "mkdir -p $DEST/port/oracle" || { echo "cannot reach $CL_CHECK_REMOTE" >&2; exit 2; }
  rsync -a -e "$SSH" --delete --exclude /native/out "$ROOT/native" "$ROOT/content" "$CL_CHECK_REMOTE:$DEST/" \
    && rsync -a -e "$SSH" "$ROOT/port/check.sh" "$ROOT/port/check-fields.py" "$CL_CHECK_REMOTE:$DEST/port/" \
    && { [ ! -d "$ROOT/packages" ] || rsync -a -e "$SSH" --delete --prune-empty-dirs --include '*/' --include '/packages/*/src/**' --include '/packages/*/test/**' --exclude '*' "$ROOT/packages" "$CL_CHECK_REMOTE:$DEST/"; } \
    && { [ ! -d "$ROOT/art" ] || rsync -a -e "$SSH" --prune-empty-dirs --include '*/' --include '*_table.json' --include 'tiers.json' --exclude '*' "$ROOT/art" "$CL_CHECK_REMOTE:$DEST/"; } \
    && { [ ! -d "$ROOT/docs" ] || rsync -a -e "$SSH" --prune-empty-dirs --include '*/' --include '*.md' --exclude '*' "$ROOT/docs" "$CL_CHECK_REMOTE:$DEST/"; } \
    && { [ ! -d "$ROOT/port/oracle/testnames" ] || rsync -a -e "$SSH" --delete "$ROOT/port/oracle/testnames" "$CL_CHECK_REMOTE:$DEST/port/oracle/"; } || { echo "cannot copy to $CL_CHECK_REMOTE" >&2; exit 2; }
  FORWARD=""
  for v in CL_CHECK_SLOTS CL_CHECK_JOBS CL_CHECK_TIDY CL_CHECK_TIMEOUT CL_CHECK_CXX CL_CHECK_LIST CL_CHECK_KEEP; do
    [ -n "${!v:-}" ] && FORWARD="$FORWARD $v=$(printf '%q' "${!v}")"
  done
  $SSH "$CL_CHECK_REMOTE" "bash -lc 'cd $DEST && env$FORWARD port/check.sh $(printf '%q' "$TARGET")'"
  exit $?
fi

# ---- tools and settings ---------------------------------------------------------------------------------------------
# Messages of the compiler and the linker in English, whatever the machine is set to.
export LC_ALL=C LANG=C
CXX=${CL_CHECK_CXX:-clang++}
for tool in "$CXX" clang-format clang-tidy sha256sum flock python3; do
  command -v "$tool" >/dev/null || { echo "$tool not found on $(hostname); to check on the build machine set CL_CHECK_REMOTE=<its ssh name>" >&2; exit 2; }
done
CACHE=${CL_CHECK_CACHE:-$HOME/.cache/cyberlane-port}
JOBS=${CL_CHECK_JOBS:-4}
SLOTS=${CL_CHECK_SLOTS:-$(( ($(nproc) + 1) / 2 ))}
mkdir -p "$CACHE/obj" "$CACHE/slots"
WORK=$(mktemp -d "${TMPDIR:-/tmp}/cl-check.XXXXXXXX") || exit 2
trap 'rm -rf "$WORK"' EXIT
cd "$ROOT" || exit 2

FLAGS=$(grep -v '^[[:space:]]*#' native/cmake/flags.txt | grep -v '^[[:space:]]*$' | tr '\n' ' ')
# Third-party code a module brings (Lua for the script host): native/third_party/check.inc.sh, kept beside the
# code it builds, may define
#   third_party_flags <module> <the modules it builds on>      prints extra compiler flags for files of that module
#   third_party_sources <module> <the modules it builds on>    prints the third-party sources a test of it links
#   third_party_compile <source> <object>                      compiles one of them (its own language and flags)
# shellcheck disable=SC1091
[ -f native/third_party/check.inc.sh ] && . native/third_party/check.inc.sh
TARGET_MODULE=$(echo "${TARGET#native/}" | sed 's|^tests/||' | cut -d/ -f1)
if declare -F third_party_flags > /dev/null; then
  FLAGS="$FLAGS $(third_party_flags "$TARGET_MODULE" "$(sed -n "s/^$TARGET_MODULE:\(.*\)$/\1/p" native/cmake/modules.txt)")"
fi
# Paths inside objects are relative to the repository, so that an object is the same from every copy of the tree.
COMPILE="$CXX $FLAGS -O1 -I$ROOT/native -ffile-prefix-map=$ROOT/= -fdiagnostics-color=never"
# What an object depends on besides its own source: the compiler, the flags and every header.
BASIS=$( { "$CXX" --version | head -1; echo "$FLAGS -O1"; find native -name '*.h' -not -path 'native/out/*' | LC_ALL=C sort | xargs sha256sum; } | sha256sum | cut -c1-32)

fail() {  # prints the collected errors, shortened, and ends with 1
  head -n "${CL_CHECK_MAX_LINES:-150}" "$WORK/errors"
  local total; total=$(wc -l < "$WORK/errors")
  [ "$total" -gt "${CL_CHECK_MAX_LINES:-150}" ] && echo "... ($total lines in all)"
  exit 1
}

# ---- one slot ---------------------------------------------------------------------------------------------------------
# Try every slot once without waiting, then wait for a random one.
acquire_slot() {
  local i
  for i in $(seq 1 "$SLOTS" | shuf); do
    exec 9>"$CACHE/slots/$i"
    flock -n 9 && return
  done
  exec 9>"$CACHE/slots/$(( RANDOM % SLOTS + 1 ))"
  flock 9
}
acquire_slot

# ---- the rules a pattern can see ---------------------------------------------------------------------------------------
# For translated code only. Exempt is platform code: native/base (it implements these rules), the bodies of
# native/net and of the Lua binding of native/script (sockets and the Lua C API need int, pointers, size_t), and
# native/third_party (not ours). Their headers follow the guide.
case "$TARGET" in
  native/third_party/*) echo "native/third_party is not checked here: it is built as it was delivered"; exit 0 ;;
esac
# A module's own list of platform code: native/<module>/platform.txt and native/tests/<module>/platform.txt, one
# shell pattern per line relative to native/ (`net/*.cpp`, `client/frame/*.cpp`, `league/cli/main.cpp`); lines with #
# are comments. The list is kept with the module; a file that matches is exempt from the pattern rules and the field
# check (also from the format with `!format` after the pattern, for generated files), not from compiling cleanly.
PLATFORM=no; UNFORMATTED=no
for list in native/*/platform.txt native/tests/*/platform.txt; do
  [ -f "$list" ] || continue
  while read -r pattern flag; do
    case "$pattern" in ''|'#'*) continue;; esac
    # shellcheck disable=SC2254
    case "${TARGET#native/}" in $pattern) PLATFORM=yes; [ "$flag" = '!format' ] && UNFORMATTED=yes;; esac
  done < "$list"
done
case "$PLATFORM:$TARGET" in
  yes:*|*:native/base/*|*:native/tests/base/*|*:native/net/*.cpp|*:native/script/vm.cpp|*:native/script/lua*.cpp) ;;
  *)
    # Comments and the contents of string literals are not code.
    sed -E 's:"([^"\\]|\\.)*":"":g; s://.*$::; /^[[:space:]]*(\/\*|\*)/d' "$TARGET" | grep -n '' > "$WORK/code"
    # Declarations that may hold a reference: `const T&` (parameters, range-for). Everything else with `&` is judged below.
    sed -E 's/const [A-Za-z_][A-Za-z0-9_:]*(<[^;(){}]*>)?&//g' "$WORK/code" > "$WORK/code-noconstref"
    ban() {  # ban <file> <pattern> <message>
      grep -P -- "$2" "$1" | sed -E "s|^([0-9]+):(.*)|$TARGET:\1: $3\n    \2|" >> "$WORK/errors"
    }
    : > "$WORK/errors"
    ban "$WORK/code" '\b(int|long|short|unsigned|signed|float|size_t|ptrdiff_t|u?int(8|16|32|64)_t)\b' \
      'a TypeScript number is a double here, also when it counts or indexes (guide: Numbers)'
    ban "$WORK/code" '#\s*include\s*<(cmath|math\.h|cstdlib|vector|array|map|set|unordered_map|unordered_set|deque|list|memory|optional|algorithm|numeric|iostream|cstdio)>' \
      'include "base/base.h" instead: translated code uses the types and functions of base (guide: What a file includes)'
    ban "$WORK/code" '\bstd::(vector|array|map|unordered_map|set|unordered_set|deque|list|shared_ptr|unique_ptr|weak_ptr|make_shared|make_unique|optional|nullopt|function|sort|stable_sort|round|lround|floor|ceil|trunc|sqrt|abs|fabs|fmod|pow|min|max|sin|cos|tan|atan2|exp|log|stod|stoi|to_string|rand|cout|cerr|printf)\b' \
      'use the type or function of base for this (guide: the table of constructs)'
    ban "$WORK/code" '\b(new\s+[A-Za-z_:]|delete\s+[A-Za-z_*\[]|malloc\s*\(|goto\b|reinterpret_cast\b|const_cast\b|using\s+namespace\b|NULL\b|printf\s*\()' \
      'not used in translated code: objects are made with base::make and base::create and live by reference (guide: Objects)'
    ban "$WORK/code-noconstref" '[A-Za-z0-9_>]&\s+[A-Za-z_][A-Za-z0-9_]*\s*[=;,)]' \
      'no C++ reference to an object, a field or an element: objects and containers are handles and are passed and held by value (guide: Objects)'
    ban "$WORK/code" '[A-Za-z0-9_>]\*\s+[A-Za-z_][A-Za-z0-9_]*\s*[=;,)]' \
      'no raw pointer: objects are held as base::Ref<T> (guide: Objects)'
    [ -s "$WORK/errors" ] && fail
    ;;
esac

# ---- field lists -----------------------------------------------------------------------------------------------------------
# A record's CL_FIELDS must name every field in order; the compiler cannot see a missing one (port/check-fields.py).
# Translated code only: the internal structs of base are not records.
case "$PLATFORM:$TARGET" in
  yes:*|*:native/base/*|*:native/tests/base/*|*:native/net/*.cpp|*:native/script/vm.cpp|*:native/script/lua*.cpp) ;;
  *) python3 "$ROOT/port/check-fields.py" "$TARGET" > "$WORK/errors" 2>&1 || fail ;;
esac

# ---- format ------------------------------------------------------------------------------------------------------------
if [ "$UNFORMATTED" = no ] && ! clang-format --style=file:native/.clang-format --dry-run -Werror "$TARGET" > "$WORK/format" 2>&1; then
  { echo "$TARGET: not in the format of native/.clang-format; the difference:"; clang-format --style=file:native/.clang-format "$TARGET" | diff "$TARGET" - | head -40; } > "$WORK/errors"
  fail
fi

# ---- compile -------------------------------------------------------------------------------------------------------------
# object <source>: prints the path of the object, from the cache or freshly compiled; errors go to $WORK/errors-<n>.
object() {
  local source=$1 key out
  key=$( { echo "$BASIS"; sha256sum < "$source"; } | sha256sum | cut -c1-40)
  out="$CACHE/obj/$key.o"
  if [ ! -f "$out" ]; then
    local tmp="$WORK/$key.o" compile="$COMPILE"
    # C code delivered by others (native/third_party): its own language and none of our warnings.
    case "$source" in *.c) compile="${CC:-clang} -O1 -w -ffp-contract=off -fno-fast-math -I$(dirname "$source")";; esac
    if [[ "$source" == native/third_party/* ]] && declare -F third_party_compile > /dev/null; then
      third_party_compile "$source" "$tmp" > "$WORK/compile-$key.log" 2>&1 || { cat "$WORK/compile-$key.log" >&2; return 1; }
    elif ! $compile -c "$source" -o "$tmp" > "$WORK/compile-$key.log" 2>&1; then
      cat "$WORK/compile-$key.log" >&2
      return 1
    fi
    mv -f "$tmp" "$out.$$" && mv -f "$out.$$" "$out"
  fi
  echo "$out"
}
export -f object; export COMPILE BASIS CACHE WORK
declare -F third_party_compile > /dev/null && export -f third_party_compile

case "$TARGET" in
  *.h)
    INCLUDE=${TARGET#native/}
    printf '#include "%s"\n#include "%s"\n' "$INCLUDE" "$INCLUDE" > "$WORK/alone.cpp"
    $COMPILE -fsyntax-only "$WORK/alone.cpp" > "$WORK/errors" 2>&1 || fail
    TIDY_FILE="$WORK/alone.cpp"
    ;;
  *)
    TARGET_OBJECT=$(object "$TARGET" 2> "$WORK/errors") || fail
    TIDY_FILE="$TARGET"
    ;;
esac

# ---- static analysis ---------------------------------------------------------------------------------------------------
if [ "${CL_CHECK_TIDY:-1}" != 0 ]; then
  if ! clang-tidy --quiet --config-file=native/.clang-tidy --header-filter="$ROOT/native/.*" "$TIDY_FILE" -- $FLAGS -I"$ROOT/native" \
      > "$WORK/tidy" 2>&1; then
    grep -v -E '^[0-9]+ (warnings?|errors?) ' "$WORK/tidy" | sed "s|$ROOT/||g" > "$WORK/errors"
    fail
  fi
fi

# ---- a test: link and run -------------------------------------------------------------------------------------------------
case "$TARGET" in
  native/tests/*.test.cpp)
    MODULE=$(echo "$TARGET" | cut -d/ -f3)
    DEPENDS=$(sed -n "s/^$MODULE:\(.*\)$/\1/p" native/cmake/modules.txt)
    # A test may use modules above its own (the protocol's snapshot test plays a match with bots and the league's
    # content): every module one of its includes names is linked too, with what that module builds on.
    for m in $(sed -n 's/^#include "\([a-z_]*\)\/.*/\1/p' "$TARGET" | LC_ALL=C sort -u); do
      [ "$m" = tests ] && continue
      grep -q "^$m:" native/cmake/modules.txt || continue
      case " $DEPENDS $MODULE " in *" $m "*) ;; *) DEPENDS="$DEPENDS $(sed -n "s/^$m:\(.*\)$/\1/p" native/cmake/modules.txt) $m";; esac
    done
    DEPENDS=$(echo $DEPENDS | tr ' ' '\n' | awk '!seen[$0]++' | grep -v "^$MODULE$" | tr '\n' ' ')
    grep -q "^$MODULE:" native/cmake/modules.txt || { echo "native/tests/$MODULE is not the test directory of a module in native/cmake/modules.txt" >&2; exit 2; }
    {
      for m in $DEPENDS $MODULE; do
        [ -d "native/$m" ] && find "native/$m" -name '*.cpp' -not -name testMain.cpp
      done
      # Test support of the module and of the modules below it (the bots' tests use the scenes of the core's tests).
      for m in $DEPENDS $MODULE; do
        [ "$m" != base ] && [ -d "native/tests/$m" ] && find "native/tests/$m" -name '*.cpp' -not -name '*.test.cpp'
      done
      # Third-party code: what native/third_party/check.inc.sh names, else Lua as C for every module that uses the script host.
      if declare -F third_party_sources > /dev/null; then third_party_sources "$MODULE" "$DEPENDS"
      else case " $DEPENDS $MODULE " in *" script "*) [ -d native/third_party/lua ] && find native/third_party/lua -name '*.c' -not -name 'lua.c' -not -name 'luac.c';; esac; fi
    } | LC_ALL=C sort -u > "$WORK/sources"
    # The objects of everything the test is linked with; a file that does not compile is not this file's failure.
    if ! xargs -P "$JOBS" -I{} bash -c 'object "$1" || { echo "$1" >> "$WORK/broken"; exit 0; }' _ {} < "$WORK/sources" > "$WORK/objects" 2> "$WORK/others"; then
      echo "blocked: could not build the objects for $TARGET"; exit 3
    fi
    MAIN_OBJECT=$(object native/base/testMain.cpp 2> "$WORK/others") || { echo "blocked: native/base/testMain.cpp does not compile"; exit 3; }
    # Everything else goes into one archive: the linker takes only what the test reaches, so a test runs as soon as
    # the files it needs exist, while other bodies of its module are still being written or do not compile.
    rm -f "$WORK/module.a"
    xargs ar rcs "$WORK/module.a" < "$WORK/objects" 2> "$WORK/ar" || { echo "blocked: could not archive the objects for $TARGET"; exit 3; }
    if ! $CXX "$TARGET_OBJECT" "$MAIN_OBJECT" "$WORK/module.a" -o "$WORK/test" > "$WORK/link" 2>&1; then
      MISSING=$(grep -c 'undefined reference\|undefined symbol' "$WORK/link")
      if [ "$MISSING" -gt 0 ]; then
        FIRST=$(sed -n "s/.*undefined reference to //p; s/.*undefined symbol: //p" "$WORK/link" | head -1 | tr -d "\140\047")
        BROKEN=""; [ -s "$WORK/broken" ] && BROKEN=" ($(wc -l < "$WORK/broken") file(s) of the module do not compile yet, first: $(LC_ALL=C sort "$WORK/broken" | head -1))"
        [ -n "${CL_CHECK_LIST:-}" ] && { LC_ALL=C sort "$WORK/broken" 2>/dev/null; sed -n "s/.*undefined reference to //p; s/.*undefined symbol: //p" "$WORK/link" | LC_ALL=C sort -u; }
        echo "blocked: cannot link, $MISSING function(s) this test uses have no body yet, first: $FIRST$BROKEN"; exit 3
      fi
      cp "$WORK/link" "$WORK/errors"; fail
    fi
    [ -n "${CL_CHECK_KEEP:-}" ] && cp "$WORK/test" "$CL_CHECK_KEEP"
    if ! CL_CONTENT="$ROOT/content" timeout "${CL_CHECK_TIMEOUT:-300}" "$WORK/test" > "$WORK/run" 2>&1; then
      RC=$?
      { grep -v '^ok - ' "$WORK/run"; [ $RC = 124 ] && echo "$TARGET: stopped after ${CL_CHECK_TIMEOUT:-300} s"; [ $RC -gt 124 ] && echo "$TARGET: the test program crashed (exit code $RC)"; } > "$WORK/errors"
      fail
    fi
    NAMES="port/oracle/testnames/$MODULE/${TARGET#native/tests/$MODULE/}"; NAMES="${NAMES%.cpp}.txt"
    if [ -f "$NAMES" ]; then
      CL_CONTENT="$ROOT/content" "$WORK/test" --list > "$WORK/listed" 2>&1
      if ! diff "$NAMES" "$WORK/listed" > "$WORK/names" 2>&1; then
        { echo "$TARGET: the tests this program runs are not the tests Node runs from the original, by name and in order (< the original, > this file):"; grep '^[<>]' "$WORK/names"; } > "$WORK/errors"
        fail
      fi
    fi
    ;;
esac
echo ok
