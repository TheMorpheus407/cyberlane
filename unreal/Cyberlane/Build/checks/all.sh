#!/usr/bin/env bash
# Every check of the engine's side in one run, for a batch that was merged: build, automation tests, the recorded
# match at fixed moments, the flow from the menu, the menu's panels and a quick match from it, the hands' check.
# Prints one line per check and ends with "CHECKS PASSED" or the first that failed. Stills go to <out dir> (default
# tmp/unreal/checks) to be looked at.
#
#   Build/checks/all.sh [out dir]
#
# Needs a staged whole-map scene (CYBERLANE_SCENE, default tmp/unreal/lane/live.json) and a recorded match
# (CYBERLANE_STREAM, no default: a replay here or an oracle stream on the build machine).
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
A="$HERE/../remote.sh"
REPO=$(cd "$HERE/../../../.." && pwd)
OUT=${1:-$REPO/tmp/unreal/checks}
SCENE=${CYBERLANE_SCENE:-$REPO/tmp/unreal/lane/live.json}
STREAM=${CYBERLANE_STREAM:?name a recorded match: a .replay.jsonl here, or remote:<oracle stream on the build machine> (port/oracle/README.md)}
mkdir -p "$OUT"
fail() { echo "CHECK FAILED: $1"; exit 1; }

"$A" build > "$OUT/build.log" 2>&1 || { grep -E "error" "$OUT/build.log" | head -20; fail "build"; }
echo "build: ok"

"$A" test > "$OUT/test.log" 2>&1 || { grep -E "Fail|Error" "$OUT/test.log" | head -20; fail "automation tests"; }
echo "tests: $(grep -c 'Result={Success}' "$OUT/test.log") passed"

rm -f "$OUT"/live-*.png
LINES_OUT=40 "$A" live "$SCENE" "$STREAM" "$OUT" 62,504 > "$OUT/live.log" 2>&1
[ "$(ls "$OUT"/live-*.png 2>/dev/null | wc -l)" = 2 ] || { tail -5 "$OUT/live.log"; fail "the recorded match wrote no stills"; }
grep -q "Fatal\|Error: " "$OUT/live.log" && { grep -E "Fatal|Error: " "$OUT/live.log" | head -5; fail "errors while the recorded match played"; }
echo "live: $(grep -o 'live [0-9:]*: [0-9]* bodies, [0-9]* structures.*fps mean)' "$OUT/live.log" | sed 's/, frame time ms mean/ at/; s/, p99.*(/ ms (/' | tr '\n' ';')"

rm -f "$OUT"/play-*.png
LINES_OUT=200 "$A" play "$SCENE" "$STREAM" "$OUT" "$HERE/flow.input" > "$OUT/flow.log" 2>&1
for step in "Boot -> Home" "Home -> Loading" "Loading -> Match" "Match -> Result" "Result -> Home"; do
  grep -q "screen $step" "$OUT/flow.log" || fail "the flow did not go $step"
done
echo "flow: menu, loading, match, result, menu"

# The menu against the C++ match server: every entry's panel in the drawer, the Local network drawer, Play.
"$A" server start > "$OUT/menu-server.log" 2>&1 || { cat "$OUT/menu-server.log"; fail "the match server for the menu did not start"; }
RESX=3840 RESY=2560 LINES_OUT=200 "$A" play "$SCENE" none "$OUT" "$HERE/menu.input" -- -CyberlaneServer=ws://127.0.0.1:8787/ws -CyberlaneUiScale=2 > "$OUT/menu.log" 2>&1
"$A" server stop > /dev/null 2>&1
grep -m3 "no shown control" "$OUT/menu.log" && fail "the menu check missed a control"
[ "$(grep -c 'press "[^"]*": .*, enabled; click' "$OUT/menu.log")" = 17 ] || fail "the menu check did not press its 17 controls enabled"
grep -q "screen Loading -> Match" "$OUT/menu.log" || fail "Play on the Quick match card started no match"
echo "menu: seven panels and the Local network drawer opened and closed, Play started a match"

LINES_OUT=400 "$A" play "$SCENE" "$STREAM" "$OUT" "$HERE/hands.input" -- -CyberlaneReplayAt=50 > "$OUT/hands.log" 2>&1
for intent in MoveTo AttackUnit AttackMoveTo ProgramDown ProgramUp CancelAim Stop UplinkKey ShopToggle ScoreboardHeld SettingSet ShiftLayer; do
  grep -q "intent $intent" "$OUT/hands.log" || fail "the hands' check sent no $intent"
done
echo "hands: $(grep -c ' intent ' "$OUT/hands.log") intents, every order among them"
echo "CHECKS PASSED (stills in $OUT)"
