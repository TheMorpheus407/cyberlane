#!/usr/bin/env bash
# Builds native/ with CMake and runs its tests.
# usage: native/build.sh [options] [command]
#   commands   all (default): configure, build, run every test
#              build: configure and build only
#              test [regex]: build, then run the tests whose name matches
#              format: rewrite native/ with clang-format        format-check: fail if clang-format would change a file
#              tidy: build with clang-tidy on every file (slow; the per-file check does this for one file)
#   options    --compiler clang|gcc   (default clang)
#              --type <CMake build type>   (default RelWithDebInfo)
#              --sanitize             address and undefined-behaviour sanitizers, in a build directory of its own; the
#                                     tests' time limits are ten times the ordinary ones (CL_TEST_TIME_FACTOR)
#              --jobs <n>             (default: all processors, fewer when memory is short)
#              --debug-info line|full (default line) what RelWithDebInfo says about the code: functions, files and lines,
#                                     enough for stack traces and the sanitizers' reports, or for a debugger the
#                                     variables too (28 GB of programs instead of 8)
#              --linker <name>        as the compiler's -fuse-ld takes it; default: lld when it is installed, else the
#                                     compiler's own, which "" asks for too
#              --no-cache             compile everything anew; else ccache, when it is installed, gives back what this or
#                                     another checkout on this machine has compiled before (its own settings hold)
#              --remote <host>        copy native/ and content/ to the host (an ssh name) and run there, when this
#                                     machine should build nothing heavy
#              --ephemeral            use a fresh remote directory and remove it on exit
# The build directory is native/out/<compiler>-<type>[-san]; it is ignored by git.
# Exit code: 0 if everything asked for succeeded.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
COMPILER=clang; TYPE=RelWithDebInfo; SANITIZE=OFF; REMOTE=""; EPHEMERAL=0; CACHE=1; DEBUG_INFO=line; LINKER=auto; FORWARD=()
# The largest file takes GCC 1.3 GB and Clang 0.6 GB, most take either a third of a GB: with a GB for each job the free
# memory is enough.
JOBS=$(nproc); FREE_GB=$(awk '/MemAvailable/ { print int($2 / 1048576) }' /proc/meminfo 2>/dev/null || true)
if [ -n "$FREE_GB" ]; then FIT=$FREE_GB; [ "$FIT" -ge 2 ] || FIT=2; [ "$JOBS" -le "$FIT" ] || JOBS=$FIT; fi
while [ $# -gt 0 ]; do
  case "$1" in
    --compiler) COMPILER=$2; FORWARD+=("$1" "$2"); shift 2;;
    --type) TYPE=$2; FORWARD+=("$1" "$2"); shift 2;;
    --sanitize) SANITIZE=ON; FORWARD+=("$1"); shift;;
    --jobs) JOBS=$2; FORWARD+=("$1" "$2"); shift 2;;
    --debug-info) DEBUG_INFO=$2; FORWARD+=("$1" "$2"); shift 2;;
    --linker) LINKER=$2; FORWARD+=("$1" "$2"); shift 2;;
    --no-cache) CACHE=0; FORWARD+=("$1"); shift;;
    --remote) REMOTE=${2:?missing remote host}; shift 2;;
    --ephemeral) EPHEMERAL=1; shift;;
    *) break;;
  esac
done
COMMAND=${1:-all}; FILTER=${2:-}

if (( EPHEMERAL )) && [[ -z $REMOTE ]]; then
  echo "--ephemeral requires --remote <host>" >&2
  exit 2
fi

if [ -n "$REMOTE" ]; then
  BUILDS="${CYBERLANE_BUILD_ROOT:-cyberlane-build}/native-builds"
  # The login shell interprets these paths in both the build and cleanup commands.
  if [[ ! $BUILDS =~ ^[a-zA-Z0-9_./-]+$ ]]; then
    echo "invalid remote build root" >&2
    exit 2
  fi
  if (( EPHEMERAL )); then
    # Allocate atomically, even for concurrent invocations from the same checkout.
    DEST=$(ssh -o BatchMode=yes "$REMOTE" "mkdir -p -- $BUILDS && mktemp -d -- $BUILDS/tmp.XXXXXXXXXXXX")
    if [[ ! ${DEST##*/} =~ ^tmp[.][a-zA-Z0-9]{12}$ || $DEST != "$BUILDS/${DEST##*/}" ]]; then
      echo "unexpected remote temporary directory" >&2
      exit 1
    fi
    # shellcheck disable=SC2329 # Invoked by the EXIT trap.
    cleanup() {
      local status=$?
      if ! ssh -o BatchMode=yes "$REMOTE" "rm -rf -- $DEST"; then
        echo "could not remove $REMOTE:$DEST" >&2
        if (( status == 0 )); then status=1; fi
      fi
      exit "$status"
    }
    trap 'cleanup' EXIT
  else
    # Keep an incremental cache per checkout.
    KEY=$(printf '%s' "$ROOT" | sha1sum | cut -c1-12)
    DEST="$BUILDS/$KEY"
    ssh -o BatchMode=yes "$REMOTE" "mkdir -p -- $DEST"
  fi
  rsync -a --delete --exclude /native/out "$ROOT/native" "$ROOT/content" "$REMOTE:$DEST/"
  # Some translated tests read the TypeScript sources and the documents of the repository (base::repoPath).
  rsync -a --delete --prune-empty-dirs --include '*/' --include '/packages/*/src/**' --include '/packages/*/test/**' --exclude '*' "$ROOT/packages" "$REMOTE:$DEST/"
  rsync -a --prune-empty-dirs --include '*/' --include '*.md' --exclude '*' "$ROOT/docs" "$REMOTE:$DEST/"
  # And the delivered assets: their tables, and for the models' tiers the files themselves (names and sizes). They
  # are large and the same for every checkout, so the host keeps one copy beside the builds and each build links it.
  rsync -a --delete "$ROOT/art" "$REMOTE:$(dirname "$DEST")/"
  ssh -o BatchMode=yes "$REMOTE" "ln -sfn ../art $DEST/art"
  # Send Bash-quoted arguments directly to Bash, bypassing the host's login shell parser.
  printf -v RUN ' %q' native/build.sh "${FORWARD[@]}" "$@"
  RC=0
  ssh -o BatchMode=yes "$REMOTE" "bash -ls" <<<"cd $DEST &&$RUN" || RC=$?
  # A format run changes sources: bring them back.
  if [ "$COMMAND" = format ]; then rsync -a --exclude /out "$REMOTE:$DEST/native/" "$ROOT/native/"; fi
  exit $RC
fi

case "$COMPILER" in
  clang) CXX=clang++;;
  gcc) CXX=g++;;
  *) echo "unknown compiler $COMPILER" >&2; exit 2;;
esac
case "$DEBUG_INFO" in
  line) LINE_INFO=ON;;
  full) LINE_INFO=OFF;;
  *) echo "unknown debug information $DEBUG_INFO" >&2; exit 2;;
esac
if [ "$LINKER" = auto ]; then LINKER=""; if command -v ld.lld >/dev/null; then LINKER=lld; fi; fi
OUT="$ROOT/native/out/$COMPILER-$TYPE"; [ $SANITIZE = ON ] && OUT="$OUT-san"
TIDY=OFF; [ "$COMMAND" = tidy ] && { TIDY=ON; OUT="$OUT-tidy"; }
LAUNCHER=""
if (( CACHE )); then
  # A launcher the environment names goes before ccache: an empty one handed to CMake would switch it off.
  LAUNCHER="${CMAKE_CXX_COMPILER_LAUNCHER:-}"
  if [ -z "$LAUNCHER" ] && command -v ccache >/dev/null; then LAUNCHER=ccache; fi
  # Paths below the checkout do not count, so that every checkout shares the cache. In depend mode a file that is not in
  # it costs no second run of the preprocessor: what it includes is read from the list the compiler writes for Ninja.
  export CCACHE_BASEDIR="${CCACHE_BASEDIR:-$ROOT}" CCACHE_DEPEND="${CCACHE_DEPEND:-1}"
fi
mkdir -p "$ROOT/native/out"
cmake -S "$ROOT/native" -B "$OUT" -G Ninja -DCMAKE_CXX_COMPILER="$CXX" -DCMAKE_BUILD_TYPE="$TYPE" \
  -DCMAKE_C_COMPILER_LAUNCHER="$LAUNCHER" -DCMAKE_CXX_COMPILER_LAUNCHER="$LAUNCHER" \
  -DCL_LINE_DEBUG_INFO=$LINE_INFO -DCL_LINKER="$LINKER" \
  -DCL_SANITIZE=$SANITIZE -DCL_TIDY=$TIDY -DCL_CONTENT_DIR="$ROOT/content" >"$OUT.configure.log" 2>&1 \
  || { cat "$OUT.configure.log"; exit 1; }

case "$COMMAND" in
  # Every part, also behind one that is not in order (-k 0).
  format|format-check) cmake --build "$OUT" -j "$(nproc)" --target "$COMMAND" -- -k 0;;
  build|tidy) cmake --build "$OUT" -j "$JOBS";;
  test) cmake --build "$OUT" -j "$JOBS" && ctest --test-dir "$OUT" --output-on-failure -j "$JOBS" ${FILTER:+-R "$FILTER"};;
  # Everything that builds is built and tested, also when one file does not compile; the exit code says it did not.
  all) BRC=0; cmake --build "$OUT" -j "$JOBS" -- -k 0 || BRC=$?; ctest --test-dir "$OUT" --output-on-failure -j "$JOBS" --timeout 900; TRC=$?; [ $BRC -eq 0 ] && exit $TRC; exit $BRC;;
  *) echo "unknown command $COMMAND" >&2; exit 2;;
esac
