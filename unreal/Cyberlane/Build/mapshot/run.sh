#!/usr/bin/env bash
# The build machine's half of a map shot (started by mapshot.sh, detached, in the run's directory there):
#   run.sh <run dir> <package dir> <scene file>
# 1. the package's own C++ match server on a free port of 127.0.0.1 (as the launcher starts it);
# 2. the packaged game without a window at 3840 x 2560 with the settings below, playing the plan (Trials/MapShot.cpp);
#    a run that ends early (a lost graphics device, the shared card full) is started again with the tiles still
#    missing, up to five times, each start waiting for room on the shared card;
# 3. every still as JPEG (quality 92), the top-down tiles' inner parts stitched into one picture (and a quarter of it),
#    small pictures for the overviews, and the index (index.py).
# Writes `status` (0 when every tile is there) and leaves everything in the run's directory.
set -uo pipefail
RUN=$1; PKG=$2; SCENE=$3
HERE=$(cd "$(dirname "$0")" && pwd)
cd "$RUN" || exit 2
echo $$ > run.pid
mkdir -p png jpg thumbs
log() { printf '%s %s\n' "$(date +%H:%M:%S)" "$*"; }
GAME=$PKG/Linux/Cyberlane.sh
SERVER=$PKG/Server/cyberlane-server
[ -x "$GAME" ] && [ -x "$SERVER" ] || { log "no package in $PKG"; echo 2 > status; exit 2; }

# The settings of the pictures, written as the game keeps a player's (Config/Linux/GameUserSettings.ini):
# Ultra, every pixel drawn, effects at High.
SETTINGS=(-CyberlanePreset=ultra -CyberlaneSetting=world.detail=ultra -CyberlaneSetting=world.light=ultra -CyberlaneSetting=world.shadows=ultra
  -CyberlaneSetting=world.textures=ultra -CyberlaneSetting=world.weather=full -CyberlaneSetting=world.plants=On -CyberlaneSetting=fx.density=High
  -CyberlaneSetting=post.antialias=tsr -CyberlaneSetting=post.bloom=On -CyberlaneSetting=post.grade=On -CyberlaneSetting=display.scale=100)
# The same cache of compiled shaders as the launcher's and the proof's.
SHADER_CACHE=${XDG_CACHE_HOME:-$HOME/.cache}/cyberlane/shaders
mkdir -p "$SHADER_CACHE"
export __GL_SHADER_DISK_CACHE=1 __GL_SHADER_DISK_CACHE_PATH="$SHADER_CACHE" __GL_SHADER_DISK_CACHE_SIZE=10737418240 __GL_SHADER_DISK_CACHE_SKIP_CLEANUP=1

stop_server() {
  [ -s server.pid ] || return 0
  kill -TERM -- "-$(cat server.pid)" 2>/dev/null
  for _ in $(seq 1 20); do kill -0 "$(cat server.pid)" 2>/dev/null || break; sleep 0.5; done
  kill -KILL -- "-$(cat server.pid)" 2>/dev/null
  rm -f server.pid
}
trap 'stop_server; [ -s game.pid ] && kill -TERM -- "-$(cat game.pid)" 2>/dev/null' EXIT

missing_plan() {  # the plan with only the tiles that have no still yet
  awk '($1 == "top" || $1 == "match") { if (system("[ -s png/" $2 ".png ]") == 0) next } { print }' plan.txt > plan-now.txt
  grep -cE '^(top|match) ' plan-now.txt
}

free_mb() { nvidia-smi --query-gpu=memory.used,memory.total --format=csv,noheader,nounits 2>/dev/null | awk -F', ' '{print $2 - $1; exit}'; }

for attempt in 1 2 3 4 5; do
  left=$(missing_plan)
  [ "$left" -gt 0 ] || break
  # The card is shared: a start without room ends in "Cannot create a Vulkan device" or out of memory. Wait for
  # 8 GB (the game takes 5 to 7 at 3840 x 2560), at most 30 minutes.
  for _ in $(seq 1 90); do [ "$(free_mb)" -gt 8000 ] && break; sleep 20; done
  log "card: $(free_mb) MB free"
  port=8840
  while ss -Hltn "sport = :$port" 2>/dev/null | grep -q .; do port=$((port + 1)); done
  CL_CONTENT=$PKG/Linux/Cyberlane/Content/Data/content setsid "$SERVER" --port "$port" --host 127.0.0.1 --log-dir "$RUN/matches" > "server-$attempt.log" 2>&1 &
  echo $! > server.pid
  for _ in $(seq 1 40); do ss -Hltn "sport = :$port" 2>/dev/null | grep -q . && break; sleep 0.5; done
  log "attempt $attempt: $left tiles, match server on $port (pid $(cat server.pid))"
  rm -rf config
  # Hours at most: 540 tiles take about 45 minutes on a quiet card.
  env -u DISPLAY -u WAYLAND_DISPLAY SDL_VIDEODRIVER=offscreen XDG_CONFIG_HOME="$RUN/config" \
    setsid timeout -k 10 10800 "$GAME" -RenderOffscreen -windowed -ResX=3840 -ResY=2560 -ForceRes -CyberlaneUiScale=2 \
    -CyberlaneScene="$SCENE" -CyberlaneServer="ws://127.0.0.1:$port/ws" -CyberlaneMapShot="$RUN/plan-now.txt" -CyberlaneMapShotOut="$RUN/png" \
    "${SETTINGS[@]}" -nosound -unattended -nosplash -stdout > "game-$attempt.log" 2>&1 &
  echo $! > game.pid
  wait "$(cat game.pid)"; rc=$?
  rm -f game.pid
  stop_server
  [ -s png/frame.json ] && [ ! -s frame.json ] && cp png/frame.json frame.json
  [ -s png/objects.json ] && [ ! -s objects.json ] && cp png/objects.json objects.json
  log "attempt $attempt ended with $rc: $(grep -c 'CYBERLANE mapshot: tile' "game-$attempt.log") tiles shot; $(grep -aE 'CYBERLANE mapshot: (done|held)|Fatal|DEVICE_LOST|Out of memory|OutOfMemory' "game-$attempt.log" | tail -3 | cut -c1-240)"
  sleep 20
done
left=$(missing_plan)
log "stills: $(ls png/*.png 2>/dev/null | wc -l), missing: $left"

# ---- JPEG, quality 92
log "jpeg"
# (extract_band: the engine's still may carry an alpha band, which a JPEG has not)
ls png/*.png | nice xargs -P 8 -I{} sh -c 'b=$(basename {} .png); [ jpg/$b.jpg -nt {} ] || vips extract_band {} "jpg/$b.jpg[Q=92]" 0 --n 3 2>/dev/null'
ls jpg/*-cam-*.jpg 2>/dev/null | nice xargs -P 8 -I{} sh -c 'vips thumbnail {} thumbs/$(basename {}) 480 2>/dev/null'

# ---- the top-down tiles' inner parts in one picture
read -r MAP COLS ROWS CW CH CL CT < <(python3 -c '
import json; p = json.load(open("tiles.json")); s = p.get("stitched")
tops = [t for t in p["tiles"] if t["set"] == "top"]
if s and len(tops) == s["cols"] * s["rows"]:   # a trial of some tiles (--only) is not stitched
    t = tops[0]; c = t["stitch"]["crop"]
    print(p["map"], s["cols"], s["rows"], c[2], c[3], c[0], c[1])
else:
    print(p["map"], 0, 0, 0, 0, 0, 0)')
if [ "$COLS" -gt 0 ]; then
  log "stitching $COLS x $ROWS"
  mkdir -p crop
  vips black crop/none.v "$CW" "$CH" --bands 3 2>/dev/null
  list=()
  mapfile -t CELLS < <(python3 -c "import sys; sys.path.insert(0, '$HERE'); from views import cell_name; [print(cell_name(c, r)) for r in range($ROWS) for c in range($COLS)]")
  for cell in "${CELLS[@]}"; do
    f=png/$MAP-top-$cell.png
    if [ -s "$f" ]; then
      vips extract_area "$f" crop/$cell-a.v "$CL" "$CT" "$CW" "$CH" 2>/dev/null && vips extract_band crop/$cell-a.v crop/$cell.v 0 --n 3 2>/dev/null
      rm -f crop/$cell-a.v
      list+=("crop/$cell.v")
    else
      list+=(crop/none.v)
    fi
  done
  nice vips arrayjoin "${list[*]}" "$MAP-top.jpg[Q=92]" --across "$COLS" 2>/dev/null
  nice vips resize "$MAP-top.jpg" "$MAP-top-quarter.jpg[Q=92]" 0.25 2>/dev/null
  nice vips thumbnail "$MAP-top.jpg" "thumbs/$MAP-top-4096.jpg" 4096 2>/dev/null
  rm -rf crop
  log "stitched: $(vipsheader "$MAP-top.jpg" 2>/dev/null), $(du -h "$MAP-top.jpg" | cut -f1)"
fi

# ---- the index
if [ -s objects.json ] && [ -s frame.json ]; then
  python3 "$HERE/index.py" tiles.json objects.json frame.json scene.json staging.json assets.json index && log "index written"
fi
echo "$([ "$left" = 0 ] && echo 0 || echo 1)" > status
log "done"
