#!/usr/bin/env bash
# Compiles every body of one module of native/ on the build machine and names those that do not compile.
# usage: port/compile_all.sh <module> [more directories below native/ ...]     e.g. port/compile_all.sh sim tests/sim
set -uo pipefail
cd "$(dirname "$0")/.." || exit 1
HOST=${CL_CHECK_REMOTE:-${CYBERLANE_BUILD_HOST:?set CYBERLANE_BUILD_HOST (see unreal/Cyberlane/Build/machines.env.example)}}; DEST=${CYBERLANE_BUILD_ROOT:-cyberlane-build}/cyberlane-allh
ssh -o BatchMode=yes "$HOST" "mkdir -p $DEST" && rsync -a --delete --exclude /native/out native content "$HOST:$DEST/" || exit 2
ssh -o BatchMode=yes "$HOST" bash -s -- "$DEST" "$@" <<'REMOTE'
cd ~/"$1" || exit 1; shift
FLAGS=$(grep -v '^[[:space:]]*#' native/cmake/flags.txt | grep -v '^[[:space:]]*$' | tr '\n' ' ')
export FLAGS; mkdir -p obj
for d in "$@"; do find "native/$d" -name '*.cpp'; done | sort | xargs -P 12 -I{} bash -c 'o=obj/$(echo {} | tr / _).o; nice clang++ $FLAGS -O1 -Inative -c {} -o $o > $o.log 2>&1 && echo "ok {}" || { echo "FAIL {}"; grep -m2 "error" $o.log; }' | grep -v "^ok " 
echo "compiled: $(for d in "$@"; do find "native/$d" -name '*.cpp'; done | wc -l) files"
REMOTE
