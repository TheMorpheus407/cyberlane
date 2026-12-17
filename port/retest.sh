#!/usr/bin/env bash
# Runs every translated test of a module again through port/check.sh (compile, link, run, names) and says which fail.
# usage: port/retest.sh <module> [parallel]       details: tmp/retest/<module>/<test>.txt
# CL_CHECK_REMOTE=<ssh host> checks on that machine, as port/check.sh says.
cd "$(dirname "$0")/.." || exit 1
M=$1; P=${2:-10}; OUT=tmp/retest/$M; rm -rf "$OUT"; mkdir -p "$OUT"
export OUT
find "native/tests/$M" -name '*.test.cpp' | sort | xargs -P "$P" -I{} bash -c 'n=$(echo {} | tr / _); CL_CHECK_TIDY=0 bash port/check.sh {} > "$OUT/$n.txt" 2>&1; echo "$? {}"' > "$OUT/summary"
echo "$M: $(grep -c '^0 ' "$OUT/summary") of $(wc -l < "$OUT/summary") test files pass"
grep -v '^0 ' "$OUT/summary"
exit 0
