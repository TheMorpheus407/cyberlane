#!/usr/bin/env bash
# The league's check on the build machine: copies the tree there and runs one step.
#   port/league/remote.sh record [case ...]     records the TypeScript commands (port/league/run.py record)
#   port/league/remote.sh build                 builds cl-league from native/ (every .cpp of the modules league builds on;
#                                               PORT_LEAGUE_OVERLAY=<branch> takes the script host's bodies from there)
#   port/league/remote.sh native [case ...]     runs the cases with cl-league
#   port/league/remote.sh compare [case ...]    recorded against native
# Nothing is compiled or played on this workstation. The copy is <build root>/cyberlane-run/port-league on the build
# machine (PORT_LEAGUE_DEST=<path below the home directory> names another, so that two checkouts do not write one copy); its
# node_modules are taken once from the oracle's copy beside it. Output of the step: tmp/league/<step>.log here.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd); HOST=${PORT_LEAGUE_HOST:-${CYBERLANE_BUILD_HOST:?set CYBERLANE_BUILD_HOST (see unreal/Cyberlane/Build/machines.env.example)}}; DEST=${PORT_LEAGUE_DEST:-${CYBERLANE_BUILD_ROOT:-cyberlane-build}/cyberlane-run/port-league}
STEP=${1:?usage: port/league/remote.sh record|build|native|compare [case ...]}; shift
cd "$ROOT" || exit 1; mkdir -p tmp/league
ssh -o BatchMode=yes "$HOST" "mkdir -p $DEST" || exit 1
rsync -a --delete --exclude /native/out "$ROOT/native" "$ROOT/content" "$HOST:$DEST/" \
  && ssh -o BatchMode=yes "$HOST" "mkdir -p $DEST/docs" && rsync -a "$ROOT/docs/design" "$HOST:$DEST/docs/" \
  && rsync -a --delete --exclude node_modules --exclude dist --exclude out "$ROOT/packages" "$HOST:$DEST/" \
  && rsync -a --exclude /port/oracle/out "$ROOT/port" "$ROOT/package.json" "$ROOT/tsconfig.json" "$HOST:$DEST/" || { echo "cannot copy to $HOST" >&2; exit 1; }
# PORT_LEAGUE_OVERLAY=<branch>: the script host's bodies and Lua from that branch are laid into the copy there (for a
# tree that does not carry them itself); nothing of it enters this tree.
if [ -n "${PORT_LEAGUE_OVERLAY:-}" ]; then
  git archive "refs/heads/$PORT_LEAGUE_OVERLAY" native/script native/third_party/lua native/third_party/musl-math native/third_party/cl | ssh -o BatchMode=yes "$HOST" "tar -x -C $DEST" || exit 1
fi
ssh -o BatchMode=yes "$HOST" bash -s -- "$DEST" "$STEP" "$@" 2>&1 <<'REMOTE' | tee "tmp/league/$STEP.log"
export PATH=$HOME/.local/opt/node/bin:$HOME/.local/bin:$PATH LC_ALL=C
DEST=$1; STEP=$2; shift 2
cd ~/"$DEST" || exit 1
[ -d node_modules ] || cp -a ../port-rec/node_modules . || exit 1
case "$STEP" in
  record) nice python3 port/league/run.py record "$@" ;;
  native) nice python3 port/league/run.py native native/out/league/cl-league "$@" ;;
  compare) python3 port/league/run.py compare "$@" ;;
  build)
    # Every body of league and of the modules it builds on, each compiled once (objects kept by content); Lua as C++
    # and musl's math as C, as the script host's check builds them. Everything but main.cpp goes into one archive, so that
    # the program links as soon as what it reaches is there; a file that does not compile is named, not fatal.
    FLAGS=$(grep -v '^[[:space:]]*#' native/cmake/flags.txt | grep -v '^[[:space:]]*$' | tr '\n' ' ')
    OUT=native/out/league; mkdir -p $OUT/obj
    DEPENDS=$(sed -n 's/^league:\(.*\)$/\1/p' native/cmake/modules.txt)
    { for m in $DEPENDS league; do [ -d native/$m ] && find native/$m -name '*.cpp' -not -name testMain.cpp; done
      [ -d native/third_party/lua ] && find native/third_party/lua -name '*.c' -not -name lua.c -not -name luac.c
      [ -d native/third_party/musl-math ] && find native/third_party/musl-math -name '*.c'; } | sort > $OUT/sources
    BASIS=$( { clang++ --version | head -1; echo "$FLAGS"; find native -name '*.h' -not -path 'native/out/*' | sort | xargs sha256sum; } | sha256sum | cut -c1-16)
    export FLAGS OUT BASIS
    compile() {
      key=$( { echo "$BASIS"; echo "$1"; sha256sum < "$1"; } | sha256sum | cut -c1-32); o=$OUT/obj/$key.o
      if [ ! -f "$o" ]; then
        case "$1" in
          native/third_party/lua/*.c) clang++ -x c++ -std=c++20 -O2 -w -ffp-contract=off -fno-fast-math -DCL_LUACONF -Inative/third_party/lua -Inative/third_party/cl -c "$1" -o "$o.tmp" ;;
          *.c) clang -std=c11 -O2 -w -ffp-contract=off -fno-fast-math -Dhidden= -Inative/third_party/cl -I"$(dirname "$1")" -c "$1" -o "$o.tmp" ;;
          *) clang++ $FLAGS -O2 -Inative -DCL_LUACONF -isystem native/third_party/lua -isystem native/third_party/cl -DCL_CONTENT_DIR="\"$PWD/content\"" -c "$1" -o "$o.tmp" ;;
        esac > "$o.log" 2>&1 || { echo "FAILED $1: $(grep -m1 error "$o.log")"; return 0; }
        mv "$o.tmp" "$o"
      fi
      echo "$1 $o" >> $OUT/objects
    }
    export -f compile; : > $OUT/objects
    nice xargs -P 10 -I{} bash -c 'compile {}' < $OUT/sources 2>&1 | head -40
    echo "$(wc -l < $OUT/objects) of $(wc -l < $OUT/sources) files compiled"
    MAIN=$(grep '^native/league/cli/main.cpp ' $OUT/objects | cut -d' ' -f2)
    [ -n "$MAIN" ] || { echo "BUILD FAILED: native/league/cli/main.cpp does not compile"; exit 1; }
    rm -f $OUT/all.a; grep -v '^native/league/cli/main.cpp ' $OUT/objects | cut -d' ' -f2 | xargs ar rcs $OUT/all.a
    clang++ "$MAIN" $OUT/all.a -o $OUT/cl-league > $OUT/link.log 2>&1 && echo "built $OUT/cl-league" \
      || { echo "LINK FAILED: $(grep -c 'undefined reference' $OUT/link.log) undefined references, first:"; grep -m8 'undefined reference' $OUT/link.log | sed 's/.*undefined reference to//' | sort -u; exit 1; }
    ;;
  *) echo "unknown step $STEP"; exit 2 ;;
esac
REMOTE
