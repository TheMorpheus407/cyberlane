#!/usr/bin/env bash
# Self-test of the TypeScript side of the oracle, against the real game:
#   - the protocol fixtures on disk are what the codec writes now
#   - the committed recordings (recordings/quick) are the files the index names, and recording the set again
#     gives the same files: the game is deterministic and the recordings fit content/ and packages/ as they are
#   - the recorder plays the league's match: same final hash as packages/league's own runner for the same seed
#   - the explainer names a field planted in the real game's state hash, its owner, and the function that wrote it
#
# usage: port/oracle/check.sh [work dir]      (from anywhere; needs node and xz; about a minute)
set -u
cd "$(dirname "$0")/../.." || exit 1
B=${1:-tmp/oracle-ts-check}
mkdir -p "$B"
N=0
fail() { echo "FAILED: $1"; [ -n "${2:-}" ] && sed 's/^/    | /' "$2"; exit 1; }
pass() { N=$((N + 1)); echo "ok  $1"; }
Q=port/oracle/recordings/quick

node port/oracle/protocol.ts --check > "$B/out" 2>&1 || fail "the protocol fixtures are not what the codec writes now" "$B/out"
pass "$(cat "$B/out")"

node -e '
const fs = require("fs"), cp = require("child_process"), crypto = require("crypto");
const index = JSON.parse(fs.readFileSync("port/oracle/sets/quick.index.json", "utf8"));
let bad = 0;
for (const m of index.matches) for (const f of [{ file: m.name + ".rec.xz", sha256: m.sha256 }, ...m.streams]) {
  const path = "port/oracle/recordings/quick/" + f.file;
  const sha = fs.existsSync(path) ? crypto.createHash("sha256").update(cp.execFileSync("xz", ["-dc", path], { maxBuffer: 1 << 30 })).digest("hex") : "missing";
  if (sha !== f.sha256) { console.log(path + ": " + (sha === "missing" ? "missing" : "is not the file the index names")); bad++; }
}
console.log(index.matches.length + " recordings and " + index.matches.reduce((a, m) => a + m.streams.length, 0) + " streams");
process.exit(bad ? 1 : 0);' > "$B/out" 2>&1 || fail "the committed recordings are not the files of sets/quick.index.json" "$B/out"
pass "the committed files are the ones the index names: $(tail -1 "$B/out")"

rm -rf "$B/quick"
node port/oracle/record.ts --set quick --check --out "$B/quick" > "$B/out" 2>&1 || fail "recording the quick set again does not give the committed recordings" "$B/out"
pass "recorded again: $(tail -1 "$B/out")"

node packages/league/src/cli/match.ts --map backstreet --mode 1v1 --seed 1 --max-minutes 3 --out "$B/league" > "$B/out" 2>&1
league=$(grep -o "final hash [0-9a-f]*" "$B/out" | cut -d' ' -f3)
mine=$(xz -dc $Q/quick-backstreet-1v1.rec.xz | tail -1 | cut -d' ' -f3)
[ -n "$league" ] && [ "$league" = "$mine" ] || fail "the league's runner ends seed 1 with hash $league, the recording with $mine" "$B/out"
pass "the recorder plays the league's match: same final hash $mine"

plant() { # tick, label, n, then the patterns the explanation must contain
  local tick=$1 label=$2 n=$3; shift 3
  node port/oracle/plant.ts $Q/quick-backstreet-1v1.rec.xz "$tick" "$label" "$n" "$B/planted.words" > "$B/out" 2>&1 || fail "planting $label at tick $tick" "$B/out"
  node port/oracle/explain.ts --recording $Q/quick-backstreet-1v1.rec.xz --tick "$tick" --words "$B/planted.words" > "$B/out" 2>&1 || fail "explaining $label at tick $tick" "$B/out"
  for pattern in "$@"; do grep -q -- "$pattern" "$B/out" || fail "planted $label at tick $tick: the explanation does not say \"$pattern\"" "$B/out"; done
  pass "planted $label: $(grep -m1 "first field" "$B/out" | sed 's/^ *//')$(grep -m1 -o "packages/sim/src/[a-zA-Z/]*\.ts:[0-9]* [A-Za-z]*" "$B/out" | sed 's/^/, written by /')"
}
plant 2000 p.credits 1 "first field that differs: p.credits of player seat 1" "packages/sim/src/systems/economy.ts:[0-9]* passiveIncome" "translated to native/sim/systems/economy.cpp"
plant 1500 e.x 12 "first field that differs: e.x of entity" "packages/sim/src/systems/movement.ts" "translated to native/sim/systems/movement.cpp"
plant 900 world.tick 0 "first field that differs: world.tick" "packages/sim/src/systems/step.ts:[0-9]* "
plant 1500 world.entities.length 0 "first field that differs: world.entities.length" "a count or an id counter differs first" "packages/sim/src/world/entity.ts"
plant 0 e.hp 3 "first field that differs: e.hp of entity" "the world differs as created"

echo "oracle TypeScript self-test: all $N cases passed"
