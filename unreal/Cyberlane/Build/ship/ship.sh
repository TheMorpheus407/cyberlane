#!/usr/bin/env bash
# From the tree to the game on this workstation, in one command: build the package on the build machine
# (package.sh), bring it here, prove that it starts and draws here, and replace the play directory as a whole,
# keeping the previous delivery beside it. Refuses while the game runs. docs/unreal/shipping.md has the details.
#
#   ship.sh [--commit <rev>] [--with <branch>]...   package the commit (default: this worktree's HEAD) and deliver it
#   ship.sh --deliver-only                         deliver the package the build machine holds from the last build
#   ship.sh --install                              install a delivery that waited in <play>.next
#   options: --no-prove-here   do not start the game on this workstation (the build machine's proof still gates)
#
# Play directory: CYBERLANE_PLAY (default ~/Games/Cyberlane), previous: <play>.prev.
# The whole script is one function, read completely before it runs: a delivery in progress is not disturbed when
# the file is changed meanwhile (bash reads a script as it goes).
main() {
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
# shellcheck disable=SC1091 # Resolved relative to this script at run time.
. "$HERE/env.sh"

PACKAGE=1; INSTALL_ONLY=0; PROVE_HERE=1; PASS=()
read -r -a WITH_DEFAULT <<<"$SHIP_WITH"
for b in "${WITH_DEFAULT[@]}"; do PASS+=(--with "$b"); done
while [ $# -gt 0 ]; do
  case "$1" in
    --commit|--with) PASS+=("$1" "$2"); shift 2;;
    --deliver-only) PACKAGE=0; shift;;
    --install) INSTALL_ONLY=1; shift;;
    --no-prove-here) PROVE_HERE=0; shift;;
    *) sed -n 2,12p "$0"; exit 2;;
  esac
done
mkdir -p "$SHIP_HOME"

game_runs() {  # true while a launcher or the game holds the play directory's lock
  exec 7>>"$PLAY_LOCK"
  if flock -n -x 7; then flock -u 7; exec 7>&-; return 1; fi
  exec 7>&-; return 0
}
owner_obs() {  # OBS is open (one started with an XDG_CONFIG_HOME of its own, as a check's, does not count)
  local pid
  for pid in $(pgrep -x 'obs|\.obs-wrapped|obs-studio' 2>/dev/null); do
    tr '\0' '\n' <"/proc/$pid/environ" 2>/dev/null | grep -q '^XDG_CONFIG_HOME=' || return 0
  done
  return 1
}
primary_size() {  # width and height of the main screen in pixels, 3840 2560 when it cannot be read
  local s
  s=$(DISPLAY=${DISPLAY:-:0} xrandr --listmonitors 2>/dev/null | awk '$2 ~ /\*/ { split($3, g, /[x+\/]/); print g[1], g[3]; exit }')
  echo "${s:-3840 2560}"
}

install_next() {
  [ -x "$PLAY_NEXT/cyberlane" ] || ship_die "nothing waits in $PLAY_NEXT"
  exec 7>>"$PLAY_LOCK"
  flock -n -x 7 || ship_die "the game was started meanwhile; the delivery waits in $PLAY_NEXT: ship.sh --install when it is closed"
  rm -rf "$PLAY_PREV"
  # The player's settings and keys live in the user's data directory (the launcher links the game's folders there);
  # an installed game from before that rule still has them in its own folder: they are carried over once.
  local data=${XDG_DATA_HOME:-$HOME/.local/share}/cyberlane part
  for part in Config User; do
    if [ ! -e "$data/$part" ] && [ -d "$PLAY/Game/Cyberlane/Saved/$part" ] && [ ! -L "$PLAY/Game/Cyberlane/Saved/$part" ]; then
      mkdir -p "$data" && cp -a "$PLAY/Game/Cyberlane/Saved/$part" "$data/$part" && ship_log "ship: $part of the installed game carried over into $data"
    fi
  done
  if [ -d "$PLAY" ]; then mv "$PLAY" "$PLAY_PREV"; fi
  mv "$PLAY_NEXT" "$PLAY"
  flock -u 7; exec 7>&-
  local apps=${XDG_DATA_HOME:-$HOME/.local/share}/applications
  mkdir -p "$apps"
  sed "s#@PLAY@#$PLAY#g" "$HERE/launcher/cyberlane.desktop" >"$apps/cyberlane.desktop"
  ship_log "ship: installed $PLAY ($(du -sh "$PLAY" | cut -f1)); previous in $PLAY_PREV; menu entry $apps/cyberlane.desktop"
}

if [ "$INSTALL_ONLY" = 1 ]; then install_next; exit 0; fi
game_runs && ship_die "the game runs on this workstation; nothing is delivered while it runs"

T0=$(date +%s)
if [ "$PACKAGE" = 1 ]; then
  SHIP_RUN=$(date +%Y%m%d-%H%M%S) "$HERE/package.sh" "${PASS[@]}"
fi
T_PACKAGE=$(( $(date +%s) - T0 ))

# ---- bring the package here ---------------------------------------------------------------------------------------
ship_log "ship: fetching the package into $PLAY_NEXT"
T1=$(date +%s)
rm -rf "$PLAY_NEXT"; mkdir -p "$PLAY_NEXT/Game"
LINK=(); [ -d "$PLAY/Game" ] && LINK=(--link-dest="$PLAY/Game")
# Unchanged files are hard links to the current delivery: fast, and no second copy on the disk.
rsync -a --delete "${LINK[@]}" "$AT$REMOTE_REL/package/Linux/" "$PLAY_NEXT/Game/"
# The launcher lives one level above the engine archive. Keep the notices beside it.
mv "$PLAY_NEXT/Game/Licenses" "$PLAY_NEXT/Game/LIESMICH.txt" "$PLAY_NEXT/"
python3 "$HERE/licenses.py" check "$SHIP_HOME/tree" "$PLAY_NEXT"
if on_host "test -x $REMOTE_REL/package/Server/cyberlane-server"; then
  rsync -a "$AT$REMOTE_REL/package/Server/" "$PLAY_NEXT/Server/"
fi
if on_host "test -f $REMOTE_REL/package/Replays/default.replay.jsonl"; then
  rsync -a "$AT$REMOTE_REL/package/Replays/" "$PLAY_NEXT/Replays/"
fi
cp -a "$SHIP_HOME/scenes" "$PLAY_NEXT/Scenes"
install -m 755 "$HERE/launcher/cyberlane" "$PLAY_NEXT/cyberlane"
T_FETCH=$(( $(date +%s) - T1 ))

# ---- what was delivered -------------------------------------------------------------------------------------------
TREE="$SHIP_HOME/tree"
PROTOCOL=$(sed -n 's/^export const PROTOCOL_VERSION = \([0-9]*\);.*/\1/p' "$TREE/packages/protocol/src/messages.ts" 2>/dev/null)
for h in "$TREE"/native/protocol/*.h; do  # the C++ protocol, once it exists, is what the game speaks
  [ -f "$h" ] || continue
  v=$(sed -n 's/.*PROTOCOL_VERSION *= *\([0-9]*\);.*/\1/p' "$h" | head -1); [ -n "$v" ] && PROTOCOL=$v
done
LAST_TIMES=""
for log_dir in "$SHIP_HOME"/logs/*/; do
  if [ "$log_dir" -nt "$LAST_TIMES" ]; then LAST_TIMES=$log_dir; fi
done
python3 - "$PLAY_NEXT/ship.json" "$SHIP_HOME" "${PROTOCOL:-}" "$DEFAULT_SCENE" "$SHIP_CONFIG" "$T_PACKAGE" "$T_FETCH" "${LAST_TIMES}times.tsv" <<'EOF'
import json, os, subprocess, sys, time
out, home, protocol, scene, config, t_package, t_fetch, times = sys.argv[1:9]
def du(p):
    return int(subprocess.run(["du", "-sb", p], capture_output=True, text=True).stdout.split()[0])
steps = {}
if os.path.exists(times):
    for line in open(times):
        name, seconds, rc = line.split()
        steps[name] = int(seconds)
info = {
    "built_from": open(os.path.join(home, "built-from")).read().strip() if os.path.exists(os.path.join(home, "built-from")) else "",
    "delivered": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
    "protocol": int(protocol) if protocol else None,
    "scene": scene,
    "config": config,
    "bytes": du(os.path.dirname(out) + "/Game"),
    "seconds": {"package": int(t_package), "fetch": int(t_fetch), "steps": steps},
}
json.dump(info, open(out, "w"), indent=1)
EOF

# ---- icon and menu entry template ---------------------------------------------------------------------------------
if [ -f "$SHIP_HOME/proof-build/still.jpg" ]; then
  python3 -c '
import sys
from PIL import Image
im = Image.open(sys.argv[1]); w, h = im.size; s = min(w, h)
im.crop(((w - s) // 2, (h - s) // 2, (w + s) // 2, (h + s) // 2)).resize((256, 256), Image.LANCZOS).save(sys.argv[2])
' "$SHIP_HOME/proof-build/still.jpg" "$PLAY_NEXT/cyberlane.png" || true
  mkdir -p "$PLAY_NEXT/proof"; cp "$SHIP_HOME/proof-build/still.jpg" "$PLAY_NEXT/proof/build-machine.jpg"
fi

# ---- prove it here ------------------------------------------------------------------------------------------------
HERE_RESULT="not run"
if [ "$PROVE_HERE" = 0 ]; then HERE_RESULT="skipped (--no-prove-here)"
elif owner_obs; then HERE_RESULT="skipped: OBS is open, nothing heavy starts during a recording"
elif game_runs; then HERE_RESULT="skipped: the game runs"
else
  read -r PW PH < <(primary_size)
  mkdir -p "$PLAY_NEXT/proof"
  ship_log "ship: proving here at ${PW}x${PH}, offscreen, at most a minute"
  if "$HERE/prove.sh" "$PLAY_NEXT" "$SHIP_HOME/proof-here" "$PW" "$PH"; then
    HERE_RESULT="passed"
    cp "$SHIP_HOME/proof-here/still.jpg" "$PLAY_NEXT/proof/workstation.jpg"
    cp "$SHIP_HOME/proof-here/game.log" "$PLAY_NEXT/proof/workstation.log"
    # The connected match, the launcher's own way: its server, the game, Enter and one click, a frame, all ended.
    # A delivery with a recorded match plays that instead and has nothing to connect.
    if [ ! -f "$PLAY_NEXT/Replays/default.replay.jsonl" ]; then
      ship_log "ship: the connected match here, offscreen, at most a minute"
      if "$HERE/connect.sh" "$PLAY_NEXT" "$SHIP_HOME/connect-here" "$PW" "$PH" >"$SHIP_HOME/connect-here.txt" 2>&1; then
        HERE_RESULT="passed, connected match passed"
        cp "$SHIP_HOME/connect-here.txt" "$PLAY_NEXT/proof/connected.txt"
        python3 -c 'import sys; from PIL import Image; Image.open(sys.argv[1]).convert("RGB").save(sys.argv[2], quality=88)' "$SHIP_HOME/connect-here/play-moved.png" "$PLAY_NEXT/proof/connected.jpg" 2>/dev/null || true
      else
        cat "$SHIP_HOME/connect-here.txt" >&2
        ship_die "the connected match on this workstation failed: $SHIP_HOME/connect-here/game.log; the delivery stays in $PLAY_NEXT and is not installed"
      fi
    fi
  else
    ship_die "the proof on this workstation failed: $SHIP_HOME/proof-here/game.log; the delivery stays in $PLAY_NEXT and is not installed"
  fi
fi
python3 -c 'import json,sys; p=sys.argv[1]; d=json.load(open(p)); d["proof_here"]=sys.argv[2]; json.dump(d, open(p,"w"), indent=1)' "$PLAY_NEXT/ship.json" "$HERE_RESULT"
ship_log "ship: proof here: $HERE_RESULT"

install_next
ship_log "ship: done in $(( $(date +%s) - T0 )) s (package $T_PACKAGE s, fetch $T_FETCH s)"
}
main "$@"; exit $?
