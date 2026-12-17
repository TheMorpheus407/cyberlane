#!/usr/bin/env bash
# The same seeds give the same matches whatever the number of threads: runs one comparison of builds with real
# matches on 0, 1, 3 and 11 worker threads and compares what it writes (measured seconds apart).
# Run on the build machine in the league's copy, after `port/league/remote.sh build`:
#   ssh <build host> 'bash ~/<build root>/cyberlane-run/port-league/port/league/threads.sh'
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 1
export CL_CONTENT="$PWD/content"
OUT=tmp/league/threads; rm -rf $OUT; mkdir -p $OUT
for n in 0 1 3 11; do
  nice native/out/league/cl-league compare --map backstreet --mode 1v1 --seeds 1-2 --builds poke,burst,tank,zone --jobs $n --out $OUT/$n.json > $OUT/$n.txt 2>/dev/null || { echo "jobs $n failed"; exit 1; }
  sed -E 's/"wallSeconds": ?[0-9.e+-]+/"wallSeconds":_/g' $OUT/$n.json > $OUT/$n.clean
done
bad=0
for n in 1 3 11; do cmp -s $OUT/0.clean $OUT/$n.clean && echo "$n threads: the same as in one thread" || { echo "$n threads: DIFFERS"; bad=1; }; done
exit $bad
