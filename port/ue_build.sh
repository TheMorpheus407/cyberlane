#!/usr/bin/env bash
# Builds native/ on the build machine with the compiler and C++ library the Unreal game is linked with (the engine's
# clang 20 and libc++: unreal/Cyberlane/Build/ship/ue-clang.cmake) and runs the tests with it. This is the build whose
# static libraries the package links; it is stricter than the per-file check (port/check.sh, the system's Clang and
# libstdc++), so a change of native/ is finished only when this build is green. The host is CL_CHECK_REMOTE, or else
# CYBERLANE_BUILD_HOST; the engine there is UE_ROOT, or else CYBERLANE_ENGINE_ROOT (a path on the host).
# usage: port/ue_build.sh [target...]        without a target: everything, then every test that built
# Output: tmp/ue-build.log; the last lines say what failed. Exit 0 when everything asked for built (and passed).
# One copy per worktree on the host; two runs from the same worktree wait for each other.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd); HOST=${CL_CHECK_REMOTE:-${CYBERLANE_BUILD_HOST:?set CYBERLANE_BUILD_HOST (see unreal/Cyberlane/Build/machines.env.example)}}
KEY=$(printf '%s' "$ROOT" | sha1sum | cut -c1-12); DEST=${CYBERLANE_BUILD_ROOT:-cyberlane-build}/cyberlane-native-ue/$KEY
ENGINE=${UE_ROOT:-${CYBERLANE_ENGINE_ROOT:?set CYBERLANE_ENGINE_ROOT (see unreal/Cyberlane/Build/machines.env.example)}}
cd "$ROOT" || exit 1; mkdir -p tmp
LOG=${UE_BUILD_LOG:-tmp/ue-build.log}
ssh -o BatchMode=yes "$HOST" "mkdir -p $DEST" || exit 2
exec 8> "tmp/.ue-build.lock"; flock 8
rsync -a --delete --exclude /native/out "$ROOT/native" "$ROOT/content" "$ROOT/unreal/Cyberlane/Build/ship/ue-clang.cmake" "$HOST:$DEST/" || exit 2
rsync -a --delete --prune-empty-dirs --include '*/' --include '/packages/*/src/**' --include '/packages/*/test/**' --exclude '*' "$ROOT/packages" "$HOST:$DEST/"
rsync -a --prune-empty-dirs --include '*/' --include '*.md' --exclude '*' "$ROOT/docs" "$HOST:$DEST/"
rsync -a --prune-empty-dirs --include '*/' --include '*_table.json' --include 'tiers.json' --exclude '*' "$ROOT/art" "$HOST:$DEST/"  # the tables the layout's tests read
ssh -o BatchMode=yes "$HOST" bash -s -- "$DEST" "$ENGINE" "$@" > "$LOG" 2>&1 <<'REMOTE'
export PATH=$HOME/.local/bin:$PATH
cd ~/"$1" || exit 1; UE_ROOT=$2; shift 2
cmake -S native -B out -G Ninja -DCMAKE_TOOLCHAIN_FILE="$PWD/ue-clang.cmake" -DUE_ROOT="$UE_ROOT" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCL_CONTENT_DIR="$PWD/content" > out.configure.log 2>&1 || { tail -30 out.configure.log; echo "CONFIGURE FAILED"; exit 1; }
if [ $# -gt 0 ]; then nice cmake --build out -j 12 --target "$@" -- -k 0 > out.build.log 2>&1; else nice cmake --build out -j 12 -- -k 0 > out.build.log 2>&1; fi
rc=$?
grep -E "error:|FAILED:" out.build.log | sed "s|$PWD/||g" | sort | uniq -c | sort -rn | head -60
[ $rc -eq 0 ] || echo "BUILD FAILED for the targets above; the tests that were built run all the same"
ls -l out/libcl_*.a | awk '{print "lib:", $5, $9}'
[ $# -gt 0 ] && exit $rc
ctest --test-dir out -j 8 --timeout 900 > out.test.log 2>&1
grep -E "tests passed|\(Failed\)|Not Run|Timeout" out.test.log | tail -40
grep -q "100% tests passed" out.test.log || rc=1
exit $rc
REMOTE
RC=$?
tail -45 "$LOG"
exit $RC
