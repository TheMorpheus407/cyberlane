#!/usr/bin/env bash
# Builds the proof programs and runs native/tests/net/proof/interop.mjs, from the root of a checkout that has its
# node_modules (on the build machine): native/tests/net/proof/run.sh [<dir> <version>]...
# The log goes to tmp/remote-out/interop.log as well.
set -uo pipefail
export PATH=$HOME/.local/bin:$HOME/.local/opt/node/bin:$PATH
OUT=native/out/proof
cmake -S native/tests/net -B "$OUT" -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang >/dev/null || exit 1
cmake --build "$OUT" --target proof_client proof_server >/dev/null || exit 1
mkdir -p tmp/remote-out
node native/tests/net/proof/interop.mjs "$OUT" "$@" 2>&1 | grep -v -e ExperimentalWarning -e trace-warnings | tee tmp/remote-out/interop.log
exit "${PIPESTATUS[0]}"
