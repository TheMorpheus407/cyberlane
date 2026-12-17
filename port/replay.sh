#!/usr/bin/env bash
# Builds the replayer of the rules core on the build machine and replays recorded matches of the first set.
# usage: port/replay.sh [match...]          all twenty without a name; a name is e.g. backstreet-1v1-default
#        PORT_REPLAY_ARGS="--until 3000" port/replay.sh backstreet-1v1-default
#
# Nothing is compiled or replayed on this workstation. The tree (native/, content/, packages/, port/) is copied to
# the copy that holds the recordings (<build root>/cyberlane-run/port-rec on the build machine, restored there with
# `node port/oracle/record.ts --set first`); the recordings themselves are never copied or deleted.
# Per match one line: `identical` or the replayer's report of the first divergence with the explainer's part
# (the field, who wrote it, the translated file). Everything is kept in tmp/replay/<match>.txt here.
# Exit code: 0 all identical, 3 a match diverged, 1 the replayer did not build, 2 a core threw.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
# PORT_REPLAY_DEST=<path below the home directory>: a copy of one's own that holds the recordings of this tree
# (after a change of the rules or of content/: record the first set there, then replay there).
HOST=${PORT_REPLAY_HOST:-${CYBERLANE_BUILD_HOST:?set CYBERLANE_BUILD_HOST (see unreal/Cyberlane/Build/machines.env.example)}}; DEST=${PORT_REPLAY_DEST:-${CYBERLANE_BUILD_ROOT:-cyberlane-build}/cyberlane-run/port-rec}; JOBS=${PORT_REPLAY_JOBS:-10}
cd "$ROOT" || exit 1
rsync -a --delete --exclude /native/out "$ROOT/native" "$ROOT/content" "$HOST:$DEST/" \
  && rsync -a --exclude node_modules --exclude dist "$ROOT/packages" "$HOST:$DEST/" \
  && rsync -a --exclude /port/oracle/out "$ROOT/port" "$HOST:$DEST/" || { echo "cannot copy to $HOST" >&2; exit 1; }
rm -rf tmp/replay; mkdir -p tmp/replay
ssh -o BatchMode=yes "$HOST" bash -s -- "$DEST" "$JOBS" "${PORT_REPLAY_ARGS:-_}" "$@" > tmp/replay/run.log 2>&1 <<'REMOTE'
export PATH=$HOME/.local/opt/node/bin:$HOME/.local/bin:$PATH
DEST=$1; JOBS=$2; EXTRA=$3; shift 3; [ "$EXTRA" = _ ] && EXTRA=""
cd ~/"$DEST" || exit 1
OUT=native/out/replay; mkdir -p native/out
cmake -S native -B $OUT -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release -DCL_CONTENT_DIR="$PWD/content" > $OUT.configure.log 2>&1 || { cat $OUT.configure.log; exit 1; }
nice cmake --build $OUT -j 12 --target oracle_replay > $OUT.build.log 2>&1 || { grep -m 40 -B2 -A12 "error" $OUT.build.log; echo "BUILD FAILED"; exit 1; }
rm -rf tmp/replay; mkdir -p tmp/replay
if [ $# -gt 0 ]; then NAMES="$*"; else NAMES=$(ls port/oracle/out/first/*.rec.xz | xargs -n1 basename | sed 's/\.rec\.xz$//'); fi
export CL_CONTENT="$PWD/content"
printf '%s\n' $NAMES | xargs -P "$JOBS" -I{} bash -c 'timeout 3600 nice '"$OUT"'/oracle/oracle_replay port/oracle/out/first/{}.rec.xz --dump tmp/replay/{}.dump '"$EXTRA"' > tmp/replay/{}.txt 2>&1; echo "exit $?" >> tmp/replay/{}.txt'
exit 0
REMOTE
RC=$?
rsync -a --exclude '*.dump' "$HOST:$DEST/tmp/replay/" tmp/replay/ 2>/dev/null
if [ $RC -ne 0 ]; then tail -60 tmp/replay/run.log; exit 1; fi
WORST=0
for f in tmp/replay/*.txt; do
  name=$(basename "$f" .txt); code=$(sed -n 's/^exit //p' "$f" | tail -1)
  case "$code" in
    0) echo "$name: identical";;
    3) echo "$name: DIVERGED  $(grep -m1 -i 'diverged' "$f" | cut -c1-160)"; [ $WORST -lt 3 ] && WORST=3;;
    *) echo "$name: exit $code  $(grep -v '^exit' "$f" | tail -1 | cut -c1-200)"; WORST=2;;
  esac
done
exit $WORST
