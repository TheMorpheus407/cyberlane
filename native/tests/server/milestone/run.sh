#!/usr/bin/env bash
# Builds cyberlane_server with the main build and runs the milestone over sockets (wire.mjs), from the root of a
# checkout that has its node_modules (on the build machine).
# usage: native/tests/server/milestone/run.sh [mode] [map] [seed] [speed]       log: tmp/remote-out/wire.log
set -uo pipefail
export PATH=$HOME/.local/bin:$HOME/.local/opt/node/bin:$PATH
OUT=native/out/milestone
# CL_SERVER_BINARY=<path>: a cyberlane_server that is built already (the machine is shared; a whole build is heavy).
if [ -n "${CL_SERVER_BINARY:-}" ]; then mkdir -p tmp/remote-out; CL_CONTENT="$PWD/content" node native/tests/server/milestone/wire.mjs "$CL_SERVER_BINARY" "$@" 2>&1 | grep -v -e ExperimentalWarning -e trace-warnings | tee tmp/remote-out/wire.log; exit "${PIPESTATUS[0]}"; fi
cmake -S native -B "$OUT" -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang -DCL_CONTENT_DIR="$PWD/content" >/dev/null || exit 1
cmake --build "$OUT" -j 8 --target cyberlane_server 2>&1 | grep -E "error|FAILED" | head -20
[ -x "$OUT/cyberlane_server" ] || exit 1
mkdir -p tmp/remote-out
CL_CONTENT="$PWD/content" node native/tests/server/milestone/wire.mjs "$OUT/cyberlane_server" "$@" 2>&1 | grep -v -e ExperimentalWarning -e trace-warnings | tee tmp/remote-out/wire.log
exit "${PIPESTATUS[0]}"
