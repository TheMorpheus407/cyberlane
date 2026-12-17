#!/usr/bin/env bash
# Compiles every header of the seam (native/client/view) on its own, with warnings as errors.
# usage: check_view.sh        (needs g++ or clang++ with C++20; runs anywhere, in seconds)
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
NATIVE=$(cd "$HERE/../../../native" && pwd)
CXX=${CXX:-$(command -v g++ || command -v clang++)}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
bad=0
for header in "$NATIVE"/client/view/*.h; do
  name=$(basename "$header")
  printf '#include "client/view/%s"\nint main() { return 0; }\n' "$name" > "$TMP/one.cpp"
  if ! "$CXX" -std=c++20 -fsyntax-only -Wall -Wextra -Wpedantic -Werror -I "$NATIVE" "$TMP/one.cpp"; then
    echo "FAILED: $name"
    bad=1
  fi
done
[ $bad = 0 ] && echo "view headers: all compile on their own"
exit $bad
