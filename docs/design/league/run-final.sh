#!/usr/bin/env bash
# Final runs. "before": the price function of the first draft with the bots and the league of the later state.
# "after": the later state as a whole. Every step keeps a journal, so the script can be started again.
set -u
ROOT=${ROOT:?set ROOT to a scratch directory that holds the two snapshot copies snap-old and snap-after}
B=$ROOT/runs/final/before
A=$ROOT/runs/final/after
mkdir -p "$B" "$A"
L=packages/league/src/cli
step() { # name dir command...
  local name=$1; shift
  local dir=$1; shift
  [ -f "$dir/$name.done" ] && return 0
  { time "$@" ; } > "$dir/$name.txt" 2>&1
  touch "$dir/$name.done"
}

cd "$ROOT/snap-old" || exit 1
step backstreet "$B" node $L/compare.ts --map backstreet --mode 1v1 --seeds 1-20 --markdown --journal "$B/backstreet.jsonl"
step district "$B" node $L/compare.ts --map district --mode 4v4 --seeds 1-6 --markdown --journal "$B/district.jsonl"
step search "$B" node $L/search.ts --out "$B/search" --seed 1 --generations 8 --population 40
step top-backstreet "$B" node $L/evaluate.ts --in "$B/search/top.json" --rounds 3 --markdown --journal "$B/top-backstreet.jsonl"
step top-district "$B" node $L/evaluate.ts --in "$B/search/top.json" --map district --rounds 1 --markdown --journal "$B/top-district.jsonl"

cd "$ROOT/snap-after" || exit 1
step backstreet "$A" node $L/compare.ts --map backstreet --mode 1v1 --seeds 1-20 --markdown --journal "$A/backstreet.jsonl"
step district "$A" node $L/compare.ts --map district --mode 4v4 --seeds 1-6 --markdown --journal "$A/district.jsonl"
step top-backstreet "$A" node $L/evaluate.ts --in "$B/search/top.json" --rounds 3 --markdown --journal "$A/top-backstreet.jsonl"
step top-district "$A" node $L/evaluate.ts --in "$B/search/top.json" --map district --rounds 1 --markdown --journal "$A/top-district.jsonl"
step backstreet-dodging "$A" node $L/compare.ts --map backstreet --mode 1v1 --seeds 1-12 --dodging --markdown --journal "$A/backstreet-dodging.jsonl"
step district-dodging "$A" node $L/compare.ts --map district --mode 4v4 --seeds 1-3 --dodging --markdown --journal "$A/district-dodging.jsonl"
step search "$A" node $L/search.ts --out "$A/search" --seed 1 --generations 8 --population 40
step search-top-district "$A" node $L/evaluate.ts --in "$A/search/top.json" --map district --rounds 1 --markdown --journal "$A/search-top-district.jsonl"
step search-credits "$A" node $L/search.ts --out "$A/search-credits" --seed 3 --generations 3 --population 30 --focus credits
step search-drawbacks "$A" node $L/search.ts --out "$A/search-drawbacks" --seed 4 --generations 3 --population 30 --focus drawbacks
step rates-backstreet "$A" node $L/rates.ts --map backstreet --mode 1v1 --seeds 1-6
step rates-district "$A" node $L/rates.ts --map district --mode 4v4 --seeds 1-2
step kits "$A" node $L/compare.ts --map backstreet --mode 1v1 --seeds 1-6 --builds burst,burst.kit,poke,poke.kit,zone,zone.kit,assassin,assassin.kit,tank,tank.kit,onhit,onhit.kit
step wave-backstreet "$A" node $L/evaluate.ts --in "$ROOT/../docs/design/league/wave-specialists.json" --rounds 5 --markdown
step wave-district "$A" node $L/evaluate.ts --in "$ROOT/../docs/design/league/wave-specialists.json" --map district --rounds 2 --markdown
echo done > "$ROOT/runs/final/DONE"
