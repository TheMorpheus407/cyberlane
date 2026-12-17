#!/usr/bin/env bash
# Formats files of native/ with native/.clang-format on the build machine (for a workstation without clang-format)
# and brings them back. The host is CL_CHECK_REMOTE, or else CYBERLANE_BUILD_HOST.
# usage: port/format.sh <file below native/>...
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd); HOST=${CL_CHECK_REMOTE:-${CYBERLANE_BUILD_HOST:?set CYBERLANE_BUILD_HOST (see unreal/Cyberlane/Build/machines.env.example)}}; F=${CYBERLANE_BUILD_ROOT:-cyberlane-build}/cyberlane-format
cd "$ROOT"
for f in "$@"; do
  ssh -o BatchMode=yes "$HOST" "mkdir -p $F && cat > $F/.clang-format" < native/.clang-format
  D="$F/$$-$RANDOM"   # clang-format orders includes by the file's own name: keep it
  ssh -o BatchMode=yes "$HOST" "bash -c 'mkdir -p $D && cd $D && cp ../.clang-format . && cat > $(basename "$f") && clang-format --style=file:.clang-format $(basename "$f"); cd && rm -rf $D'" < "$f" > "$f.formatted"
  [ -s "$f.formatted" ] || { rm -f "$f.formatted"; echo "formatting $f failed" >&2; exit 1; }
  mv "$f.formatted" "$f"
done
