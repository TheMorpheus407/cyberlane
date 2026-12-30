#!/usr/bin/env bash
# Builds native/ and runs its tests with one compiler or both, and reports every test by name in TAP, so that two
# runs can be compared with diff: "ok 12 - clang: client.tape", "not ok 13 - gcc: sim.grid".
#
# usage: tools/gate/native.sh [--compiler clang|gcc|both] [--jobs <n>] [--remote <host>] [--logs <dir>]
#   --compiler   default both, one after the other
#   --jobs       processes per build and test run (default: native/build.sh's)
#   --remote     build and test on this host (native/build.sh --remote)
#   --logs       where the complete output is kept (default: native/out/gate, ignored by git)
#
# Each compiler begins with a point of its own, "clang: build". A build that fails is "not ok" there, and the tests
# that could still be built and run are reported all the same; one that passed with a program the build could not
# renew is "not ok", because it says nothing about these sources. Whatever ends without a result (a killed run, a
# lost connection) is "not ok" as well, never silence: "clang: test run" once the tests had begun, else the build. A
# test that CTest skipped or that is disabled carries "# SKIP".
# Exit code: 0 every point is ok, 1 something is not, 2 usage. native/build.sh is $CYBERLANE_NATIVE_BUILD if that is
# set (the wrapper's own test).
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BUILD=${CYBERLANE_NATIVE_BUILD:-$ROOT/native/build.sh}
COMPILERS=(clang gcc); OPTIONS=(); LOGS="$ROOT/native/out/gate"
usage() { sed -n '5,9s/^# \{0,1\}//p' "$0" >&2; exit 2; }
while [ $# -gt 0 ]; do
  [ $# -ge 2 ] || usage
  case "$1" in
    --compiler) case "$2" in clang|gcc) COMPILERS=("$2");; both) COMPILERS=(clang gcc);; *) usage;; esac;;
    --jobs) [[ $2 =~ ^[1-9][0-9]*$ ]] || usage; OPTIONS+=(--jobs "$2");;
    --remote) [[ $2 =~ ^[A-Za-z0-9_][A-Za-z0-9_.@-]*$ ]] || usage; OPTIONS+=(--remote "$2");;
    --logs) [ -n "$2" ] || usage; LOGS=$2;;
    *) usage;;
  esac
  shift 2
done
mkdir -p "$LOGS" || exit 1

N=0; BAD=0
point() { # ok|"not ok", name, directive
  N=$((N + 1)); [ "$1" = ok ] || BAD=$((BAD + 1))
  echo "$1 $N - $2${3:+ # $3}"
}

echo "TAP version 13"
for compiler in "${COMPILERS[@]}"; do
  log="$LOGS/$compiler.log"
  "$BUILD" --compiler "$compiler" ${OPTIONS[@]+"${OPTIONS[@]}"} all >"$log" 2>&1
  rc=$?
  # CTest's result lines, "  3/219 Test  #17: client.tape ......   Passed    2.98 sec", as "<verdict><tab><name>",
  # by name: CTest prints them in the order the tests ended, which differs from run to run.
  results=$(sed -nE 's/^ *[0-9]+\/[0-9]+ +Test +#[0-9]+: +([^ ]+) \.*(.*)$/\1\t\2/p' "$log" | while IFS=$'\t' read -r name verdict; do
    case "$verdict" in
      *'***Not Run'*Disabled*|*'***Skipped'*) printf 'skip\t%s\n' "$name";;
      *'***'*) printf 'bad\t%s\n' "$name";;
      *' Passed '*) printf 'ok\t%s\n' "$name";;
      *) printf 'bad\t%s\n' "$name";;
    esac
  done | LC_ALL=C sort -t $'\t' -k2,2)
  # CTest's last line. It counts no disabled test, the "3/219" of the result lines does.
  summary=$(sed -nE 's/^[0-9]+% tests passed.* out of ([0-9]+)$/\1/p' "$log" | tail -1)
  planned=$(sed -nE 's/^ *[0-9]+\/([0-9]+) +Test +#[0-9]+: .*/\1/p' "$log" | tail -1)
  ran=$(printf '%s' "$results" | grep -c .)
  failed=$(printf '%s\n' "$results" | grep -c '^bad')
  # The build is judged by what it says itself: with failing tests the exit code alone would not tell the two apart.
  begun=$(grep -c '^Test project ' "$log")
  built=yes
  if [ "$begun" -eq 0 ] || grep -qE '^(FAILED: |ninja: (error|build stopped)|CMake Error)' "$log" ||
    { [ $rc -ne 0 ] && [ "$failed" -eq 0 ] && [ -n "$summary" ]; }; then
    built=no
  fi
  # What the build could not renew: the test programs named in its failures, or any of them when something else failed
  # (a library). CTest still runs what an earlier build left there.
  stale=$(sed -nE 's/^FAILED: (\[code=[0-9]+\] )?//p' "$log" | sed -E 's/^CMakeFiles\/t\.([^/]+)\.dir\/.*/\1/; t; s/^tests\/t\.([^/ ]+)( .*)?$/\1/; t; s/.*/*/')
  outdated() { # name
    [ $built = no ] && { [ -z "$stale" ] || grep -qxF -e '*' -e "$1" <<<"$stale"; }
  }
  if [ $built = no ]; then
    point "not ok" "$compiler: build"
    grep -E '(^|[ :])(fatal )?error:|^FAILED: |^ninja: |^CMake Error' "$log" | head -20 | sed 's/^/#   /'
  else
    point ok "$compiler: build"
  fi
  while IFS=$'\t' read -r verdict name; do
    case "$verdict" in
      ok)
        if outdated "$name"; then
          point "not ok" "$compiler: $name"
          echo "#   passed, but the failed build may have left its program from an earlier one"
        else
          point ok "$compiler: $name"
        fi;;
      skip) point ok "$compiler: $name" SKIP;;
      bad) point "not ok" "$compiler: $name";;
    esac
  done <<<"$results"
  if [ "$begun" -gt 0 ] && { [ -z "$summary" ] || [ "${planned:-0}" -ne "$ran" ]; }; then
    point "not ok" "$compiler: test run"
    echo "#   $ran of ${planned:-an unknown number of} tests reported${summary:+ (CTest counts $summary)}, exit code $rc"
  fi
  echo "# $compiler: $ran tests, $failed failed, exit code $rc, log $log"
done
echo "1..$N"
[ $BAD -eq 0 ]
