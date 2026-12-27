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
#              --sanitize             address and undefined-behaviour sanitizers, in a build directory of its own
#              --jobs <n>             (default: all processors, 4 if detection fails)
#              --remote <host>        copy native/ and content/ to the host (an ssh name) and run there, when this
#                                     machine should build nothing heavy
#              --ephemeral            use a fresh remote directory and remove it on exit
# The build directory is native/out/<compiler>-<type>[-san]; it is ignored by git.
# Exit code: 0 if everything asked for succeeded.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
COMPILER=clang; TYPE=RelWithDebInfo; SANITIZE=OFF; JOBS=""; REMOTE=""; EPHEMERAL=0; FORWARD=()
while [ $# -gt 0 ]; do
  case "$1" in
    --compiler) COMPILER=$2; FORWARD+=("$1" "$2"); shift 2;;
    --type) TYPE=$2; FORWARD+=("$1" "$2"); shift 2;;
    --sanitize) SANITIZE=ON; FORWARD+=("$1"); shift;;
    --jobs) JOBS=$2; FORWARD+=("$1" "$2"); shift 2;;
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

# Only a local build needs a job count, and an explicit --jobs always wins: detect
# after parsing (and after --remote forwarding) so a machine without nproc, such as
# stock macOS, can still start. Each probe is guarded so set -e cannot kill the
# script, and a non-positive-integer result falls through to the next probe.
if [ -z "$JOBS" ]; then
  for probe in nproc sysctl getconf; do
    command -v "$probe" >/dev/null 2>&1 || continue
    case "$probe" in
      nproc) JOBS=$(nproc 2>/dev/null) || JOBS="";;
      sysctl) JOBS=$(sysctl -n hw.ncpu 2>/dev/null) || JOBS="";;
      getconf) JOBS=$(getconf _NPROCESSORS_ONLN 2>/dev/null) || JOBS="";;
    esac
    case "$JOBS" in
      ''|*[!0-9]*|0) JOBS="";;
      *) break;;
    esac
  done
  [ -n "$JOBS" ] || JOBS=4
fi

case "$COMPILER" in
  clang) CXX=clang++;;
  gcc) CXX=g++;;
  *) echo "unknown compiler $COMPILER" >&2; exit 2;;
esac
OUT="$ROOT/native/out/$COMPILER-$TYPE"; [ $SANITIZE = ON ] && OUT="$OUT-san"
TIDY=OFF; [ "$COMMAND" = tidy ] && { TIDY=ON; OUT="$OUT-tidy"; }
mkdir -p "$ROOT/native/out"
cmake -S "$ROOT/native" -B "$OUT" -G Ninja -DCMAKE_CXX_COMPILER="$CXX" -DCMAKE_BUILD_TYPE="$TYPE" \
  -DCL_SANITIZE=$SANITIZE -DCL_TIDY=$TIDY -DCL_CONTENT_DIR="$ROOT/content" >"$OUT.configure.log" 2>&1 \
  || { cat "$OUT.configure.log"; exit 1; }

case "$COMMAND" in
  format|format-check) cmake --build "$OUT" --target "$COMMAND";;
  build|tidy) cmake --build "$OUT" -j "$JOBS";;
  test) cmake --build "$OUT" -j "$JOBS" && ctest --test-dir "$OUT" --output-on-failure -j "$JOBS" ${FILTER:+-R "$FILTER"};;
  # Everything that builds is built and tested, also when one file does not compile; the exit code says it did not.
  all) BRC=0; cmake --build "$OUT" -j "$JOBS" -- -k 0 || BRC=$?; ctest --test-dir "$OUT" --output-on-failure -j "$JOBS" --timeout 900; TRC=$?; [ $BRC -eq 0 ] && exit $TRC; exit $BRC;;
  *) echo "unknown command $COMMAND" >&2; exit 2;;
esac
