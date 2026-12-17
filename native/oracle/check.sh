#!/usr/bin/env bash
# Self-test of the oracle's tools, without the rules core: the replayer is built around the toy core, a toy match is
# recorded by the TypeScript side, and then everything that must be found is planted and must be found:
#   - the right core replays the recording identically, with and without making the players
#   - five cores with one deliberate mistake each (TOY_FAULT in toy_core.cpp) diverge at a tick, a view, an event
#     list or a player's answer, and the explanation names the field
#   - recordings damaged by hand (a hash changed, a command changed, a command dropped, the file cut) are refused,
#     and a changed hash is recognised as a fault of the recording, not of the core
#
# usage: native/oracle/check.sh [build dir]      (from the repository root; needs g++ with C++20, node, xz)
# Prints one line per case and ends with "oracle self-test: all N cases passed", or exits 1 at the first failure.
set -u
cd "$(dirname "$0")/../.." || exit 1
B=${1:-tmp/oracle-build}
mkdir -p "$B/dump"
CXX=${CXX:-g++}
FLAGS="-std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -ffp-contract=off"
N=0
fail() { echo "FAILED: $1"; [ -n "${2:-}" ] && sed 's/^/    | /' "$2"; exit 1; }
pass() { N=$((N + 1)); echo "ok  $1"; }

for f in 0 1 2 3 4 5; do
  $CXX $FLAGS -DTOY_FAULT=$f native/oracle/replay.cpp native/oracle/json.cpp native/oracle/toy_core.cpp -o "$B/replay_toy$f" || fail "the replayer does not compile (TOY_FAULT=$f)"
done
$CXX $FLAGS native/oracle/json_test.cpp native/oracle/json.cpp -o "$B/json_test" || fail "json_test does not compile"
pass "the replayer and its JSON test compile without warnings"

"$B/json_test" > "$B/json_test.out" 2>&1 || fail "the JSON reader's own test" "$B/json_test.out"
node port/oracle/hashcases.ts > "$B/hashcases.ts.out" || fail "port/oracle/hashcases.ts"
"$B/json_test" --hashes "$B/hashcases.ts.out" > "$B/hashcases.cpp.out" 2>&1 || fail "json_test --hashes" "$B/hashcases.cpp.out"
cmp -s "$B/hashcases.ts.out" "$B/hashcases.cpp.out" || { diff "$B/hashcases.ts.out" "$B/hashcases.cpp.out" | head -20; fail "value hashes differ between TypeScript and C++"; }
pass "value hashes of $(wc -l < "$B/hashcases.ts.out") JSON values are the same in TypeScript and C++"

for mode in quad duo; do
  node port/oracle/record.ts --match "{\"name\":\"toy-$mode\",\"core\":\"toy\",\"map\":\"plain\",\"mode\":\"$mode\",\"seed\":3,\"maxMinutes\":3}" --out "$B" || fail "recording the toy match ($mode)"
done
R="$B/toy-quad.rec"
[ "$(tail -1 "$R" | cut -c1)" = "X" ] || fail "the toy recording has no end line"

# ---- the right core
for mode in quad duo; do
  "$B/replay_toy0" "$B/toy-$mode.rec" > "$B/out" 2>&1 || fail "the right core must replay toy-$mode identically" "$B/out"
  grep -q "identical" "$B/out" || fail "no 'identical' in the output" "$B/out"
  "$B/replay_toy0" "$B/toy-$mode.rec" --players > "$B/out" 2>&1 || fail "the right core with its players must replay toy-$mode identically" "$B/out"
  grep -q "answers of" "$B/out" || fail "--players compared nothing" "$B/out"
done
pass "the right core replays both toy recordings identically, also with its own players"
xz -k -f "$R" && "$B/replay_toy0" "$R.xz" > "$B/out" 2>&1 || fail "replaying a .xz recording" "$B/out"
"$B/replay_toy0" - < "$R" > "$B/out" 2>&1 || fail "replaying from standard input" "$B/out"
pass "a recording is read from a file, from .xz and from standard input"

# ---- cores with one mistake each: expect exit 3, and these words in the report
expect() { # name, command..., then the patterns after "--"
  local name=$1; shift
  local cmd=()
  while [ "$1" != "--" ]; do cmd+=("$1"); shift; done
  shift
  "${cmd[@]}" > "$B/out" 2>&1
  local rc=$?
  [ $rc -eq 3 ] || fail "$name: expected exit code 3 (diverged), got $rc" "$B/out"
  for pattern in "$@"; do grep -q -- "$pattern" "$B/out" || fail "$name: the report does not say \"$pattern\"" "$B/out"; done
  pass "$name: $(grep -m1 DIVERGED "$B/out" | sed 's/^[^:]*: //')"
}
D="--dump $B/dump"
expect "fault 1 (a rounding in movement)" "$B/replay_toy1" "$R" $D -- "DIVERGED at tick" "the state after this tick" "first field that differs: p.x of player seat" "written in this tick by"
expect "fault 2 (income a tick late)" "$B/replay_toy2" "$R" $D -- "DIVERGED at tick 1 " "first field that differs: p.credits of player seat 0" "expected 0, got 1"
expect "fault 3 (a view shows too much)" "$B/replay_toy3" "$R" $D -- "the view of seat" "first field that differs: others"
expect "fault 4 (an event with a wrong tick)" "$B/replay_toy4" "$R" $D -- "the events of the window" "first field that differs: \[0\].tick"
expect "fault 5 (a player decides differently)" "$B/replay_toy5" "$R" --players $D -- "the commands of the player on seat" "differs at item" 'expected "crown", got "blade"'
"$B/replay_toy5" "$R" > "$B/out" 2>&1 || fail "fault 5 is in the player only: without --players the core must replay identically" "$B/out"
pass "fault 5 does not show without --players (the core itself is right)"
"$B/replay_toy1" "$R" --no-explain $D > "$B/out" 2>&1; [ $? -eq 3 ] && ! grep -q "first field" "$B/out" || fail "--no-explain must report without explaining" "$B/out"
pass "--no-explain reports the tick alone"
T=$(grep -m1 -o "DIVERGED at tick [0-9]*" "$B/out" | grep -o "[0-9]*$")
"$B/replay_toy1" "$R" --until $((T - 1)) > "$B/out" 2>&1 || fail "--until before the first divergence must succeed" "$B/out"
pass "--until $((T - 1)) stops before the divergence at tick $T"

# ---- streams: one seat's views in, its player's commands out, without the core's state
node port/oracle/record.ts --match '{"name":"toy-stream","core":"toy","map":"plain","mode":"quad","seed":5,"maxMinutes":3,"streams":[1,3],"streamWindows":100000}' --out "$B" || fail "recording a toy match with streams"
for seat in 1 3; do
  "$B/replay_toy0" --stream "$B/toy-stream.seat$seat.stream.jsonl" > "$B/out" 2>&1 || fail "the right player must replay the stream of seat $seat identically" "$B/out"
done
pass "streams: $(cat "$B/out")"
expect "fault 5 in a stream (the player alone, no core involved)" "$B/replay_toy5" --stream "$B/toy-stream.seat3.stream.jsonl" -- "DIVERGED at window" "first difference at \[0\].item" 'expected "crown", got "blade"'
"$B/replay_toy1" --stream "$B/toy-stream.seat3.stream.jsonl" > "$B/out" 2>&1 || fail "a stream does not depend on the core's state: the core with fault 1 must replay it" "$B/out"
pass "a stream does not depend on the core's state (the core with fault 1 replays it)"

# ---- damaged recordings against the right core
# A state hash changed: line of the 500th tick.
L=$(grep -n "^T " "$R" | sed -n 500p | cut -d: -f1)
sed "${L}s/.*/T 0123456789abcdef/" "$R" > "$B/bad-hash.rec"
expect "a recording with one hash changed" "$B/replay_toy0" "$B/bad-hash.rec" $D -- "DIVERGED at tick 500 " "THE RECORDING IS WRONG HERE"
# A command changed: the first move of seat 2 goes somewhere else.
L=$(grep -n '^S 2 {"type":"move"' "$R" | sed -n 1p | cut -d: -f1)
sed "${L}s/.*/S 2 {\"type\":\"move\",\"x\":1,\"y\":2}/" "$R" > "$B/bad-command.rec"
expect "a recording with one command changed" "$B/replay_toy0" "$B/bad-command.rec" $D -- "DIVERGED at tick 1 " "THE RECORDING IS WRONG HERE" "the two cores agree with each other"
# A command dropped: the players' answers no longer match.
sed "${L}d" "$R" > "$B/bad-dropped.rec"
expect "a recording with one command dropped (with --players)" "$B/replay_toy0" "$B/bad-dropped.rec" --players $D -- "the commands of the player on seat 2" "the player answered 1"
# A view hash changed.
L=$(grep -n "^V 1 " "$R" | sed -n 40p | cut -d: -f1)
sed "${L}s/.*/V 1 0123456789abcdef/" "$R" > "$B/bad-view.rec"
expect "a recording with one view hash changed" "$B/replay_toy0" "$B/bad-view.rec" $D -- "the view of seat 1" "THE RECORDING IS WRONG HERE"
# Cut off, and not a recording at all.
head -n 400 "$R" > "$B/bad-cut.rec"
"$B/replay_toy0" "$B/bad-cut.rec" > "$B/out" 2>&1; [ $? -eq 1 ] && grep -q "cut off" "$B/out" || fail "a recording that was cut off must be refused with exit code 1" "$B/out"
echo "hello" > "$B/bad-not.rec"
"$B/replay_toy0" "$B/bad-not.rec" > "$B/out" 2>&1; [ $? -eq 1 ] || fail "a file that is not a recording must be refused with exit code 1" "$B/out"
sed 's/"core":"toy"/"core":"sim"/' "$R" > "$B/bad-core.rec"
"$B/replay_toy0" "$B/bad-core.rec" > "$B/out" 2>&1; [ $? -eq 1 ] || fail "a recording of another core must be refused with exit code 1" "$B/out"
pass "a recording that is cut off, is not one, or is of another core is refused"

echo "oracle self-test: all $N cases passed"
