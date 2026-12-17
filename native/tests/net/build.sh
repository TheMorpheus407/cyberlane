#!/usr/bin/env bash
# Builds and tests the modules net, script and server with native/tests/net/CMakeLists.txt, until the
# main build takes them. --remote <host> copies native/ and content/ to that machine and runs there.
# usage: native/tests/net/build.sh [--remote <host>] [--compiler clang|gcc] [--sanitize] [test regex]
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
REMOTE=""; COMPILER=clang; SANITIZE=OFF; ARGS=("$@")
while [ $# -gt 0 ]; do
  case "$1" in
    --remote) REMOTE=$2; shift 2;;
    --compiler) COMPILER=$2; shift 2;;
    --sanitize) SANITIZE=ON; shift;;
    *) break;;
  esac
done
FILTER=${1:-}
if [ -n "$REMOTE" ]; then
  KEY=$(printf '%s' "$ROOT" | sha1sum | cut -c1-12)
  DEST="${CYBERLANE_BUILD_ROOT:-cyberlane-build}/native-net-builds/$KEY"
  ssh -o BatchMode=yes "$REMOTE" "mkdir -p $DEST"
  rsync -a --delete --exclude /native/out "$ROOT/native" "$ROOT/content" "$REMOTE:$DEST/"
  FORWARD=(); SKIP=0
  for a in "${ARGS[@]}"; do
    if [ $SKIP = 1 ]; then SKIP=0; continue; fi
    if [ "$a" = --remote ]; then SKIP=1; continue; fi
    FORWARD+=("$(printf '%q' "$a")")
  done
  exec ssh -o BatchMode=yes "$REMOTE" "bash -lc 'cd $DEST && native/tests/net/build.sh ${FORWARD[*]}'"
fi
case "$COMPILER" in clang) CXX=clang++; CC=clang;; gcc) CXX=g++; CC=gcc;; *) echo "unknown compiler" >&2; exit 2;; esac
OUT="$ROOT/native/out/host-$COMPILER"; [ $SANITIZE = ON ] && OUT="$OUT-san"
mkdir -p "$OUT"
cmake -S "$ROOT/native/tests/net" -B "$OUT" -G Ninja -DCMAKE_CXX_COMPILER="$CXX" -DCMAKE_C_COMPILER="$CC" -DCL_SANITIZE=$SANITIZE >"$OUT.configure.log" 2>&1 \
  || { cat "$OUT.configure.log"; exit 1; }
cmake --build "$OUT" -j "$(( ($(nproc) + 1) / 2 ))"
ctest --test-dir "$OUT" --output-on-failure -j 8 ${FILTER:+-R "$FILTER"}
