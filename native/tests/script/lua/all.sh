#!/usr/bin/env bash
# Every script stream of a recorded set, traced through the TypeScript host and replayed on native/script's LuaVm.
# Run on the build machine, from the root of a checkout that has its node_modules.
# usage: native/tests/script/lua/all.sh <directory with *.stream.jsonl[.xz]> [windows per stream]
# The traces go to tmp/remote-out/traces (they are large and not committed); the log to tmp/remote-out/traces.log.
set -uo pipefail
export PATH=$HOME/.local/bin:$HOME/.local/opt/node/bin:$PATH
DIR=$1; WINDOWS=${2:-}
OUT=tmp/remote-out/traces
rm -rf "$OUT" && mkdir -p "$OUT"
for f in "$DIR"/*.stream.jsonl*; do
  # Only script seats have a start (a bot's stream says "start":null).
  case "$(xz -dcf "$f" 2>/dev/null | head -1)" in *'"start":{'*) ;; *) continue;; esac
  name=$(basename "$f" | sed 's/\.stream\.jsonl.*//')
  node native/tests/script/lua/trace.ts stream "$f" "$OUT/$name.jsonl" $WINDOWS 2>&1 | grep -v -e ExperimentalWarning -e trace-warnings &
  while [ "$(jobs -r | wc -l)" -ge 8 ]; do sleep 1; done
done
wait
B=native/out/traces
cmake -S native/tests/net -B "$B" -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang >/dev/null || exit 1
cmake --build "$B" --target t.script.vm >/dev/null || exit 1
CL_SCRIPT_TRACES=$OUT "$B/tests/t.script.vm" 2>&1 | tee tmp/remote-out/traces.log
exit "${PIPESTATUS[0]}"
