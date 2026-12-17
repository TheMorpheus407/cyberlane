#!/usr/bin/env bash
# The whole map as pictures, exactly as the package shows the finished game, so that a fault can be found in a
# picture and traced to its object. Run from a worktree on
# this workstation; everything heavy runs on the build machine (Build/machines.sh), nothing opens on a screen.
#
#   mapshot.sh [--package] [--map district] [--sets top,cam] [--only A01,C03] [--settle 2] [--hold 0] [--ppm 200]
#   mapshot.sh --fetch <run>          fetch and finish a run that went on without this script
#
#   --package   build the package of this worktree's HEAD first (Build/ship/package.sh: tree dump assets native stage
#               cook, in a checkout and a project copy of its own); without it the copy's last package is used
#   --map       district (the delivered scene `live`) or backstreet (`live-backstreet`)
#   --sets      top (straight down, stitched into one picture) and cam (the match camera tiled over the playable area
#               and the city's edge)
#   --only      a trial run with these cells
#   --hold      the match second the picture is held at (0: the match's first frame, the own team on its pads)
#   --fog       on: the fog of war in the world as the own team sees it (default off: the whole map is seen)
#
# The project copy on the build machine is CYBERLANE_COPY (default `mapshot`), its package checkout here
# ~/.cache/cyberlane-ship-<copy>. Pictures go to CYBERLANE_MAPSHOT_OUT (default tmp/mapshot of this checkout)/<map>/:
#   tiles/<map>-top-<cell>.jpg, tiles/<map>-cam-<cell>.jpg (3840 x 2560, quality 92), <map>-top.jpg (the stitched
#   map), <map>-top-quarter.jpg, index.json and objects.json (index.py), frame.json, overview-top.jpg and
#   overview-cam.jpg (sheet.py), logs/. The build machine keeps the run's lossless stills:
#   <build root>/copies/<copy>/mapshot/<run>/png.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
BUILD=$(cd "$HERE/.." && pwd)
REPO=$(cd "$BUILD/../../.." && pwd)
. "$BUILD/machines.sh"
COPY=${CYBERLANE_COPY:-mapshot}
REL="$BUILD_ROOT/copies/$COPY"
SHIP_HOME=${CYBERLANE_SHIP_HOME:-$HOME/.cache/cyberlane-ship-$COPY}
OUT_ROOT=${CYBERLANE_MAPSHOT_OUT:-$REPO/tmp/mapshot}
log() { printf '%s %s\n' "$(date +%H:%M:%S)" "$*" >&2; }
remote() { on_host_script "set -o pipefail; U=$ROOT_THERE/copies/$COPY; $1"; }

PACKAGE=0; MAP=district; FETCH=""; PLAN_ARGS=()
while [ $# -gt 0 ]; do
  case "$1" in
    --package) PACKAGE=1; shift;;
    --map) MAP=$2; shift 2;;
    --fetch) FETCH=$2; shift 2;;
    --sets|--only|--settle|--hold|--ppm|--margin|--area|--cam-area|--step|--distance|--warmup|--top-rain|--top-volumetric|--fog) PLAN_ARGS+=("$1" "$2"); shift 2;;
    *) sed -n 2,22p "$0"; exit 2;;
  esac
done
case "$MAP" in
  district) SCENE=live; MODE=4v4;;
  backstreet) SCENE=live-backstreet; MODE=2v2;;
  *) echo "unknown map $MAP"; exit 2;;
esac
OUT=$OUT_ROOT/$MAP

if [ -z "$FETCH" ]; then
  # ---- 1. the package, built as a delivery builds it, in a checkout and a copy of its own
  if [ "$PACKAGE" = 1 ]; then
    export CYBERLANE_SHIP_HOME=$SHIP_HOME CYBERLANE_SHIP_COPY=$COPY CYBERLANE_SHIP_WITH="" CYBERLANE_DEFAULT_SCENE=live
    "$BUILD/ship/package.sh" tree
    mkdir -p "$SHIP_HOME/tree/tmp/unreal"   # remote.sh sync writes a picture there; a fresh checkout has no tmp/
    "$BUILD/ship/package.sh" dump assets native stage cook
  fi
  remote "[ -x \$U/package/Linux/Cyberlane.sh ] && [ -x \$U/package/Server/cyberlane-server ]" \
    || { echo "no package in $REL/package on the build machine (run with --package)"; exit 1; }
  [ -s "$SHIP_HOME/scenes/$SCENE.json" ] || { echo "no staged scene $SHIP_HOME/scenes/$SCENE.json (run with --package)"; exit 1; }
  python3 - "$SHIP_HOME/scenes/$SCENE.json" "$MAP" <<'EOF' || exit 1
import json, sys
s = json.load(open(sys.argv[1]))
if s["map"]["id"] != sys.argv[2]:
    sys.exit("the package's scene %s is a world of %s, not of %s: the package carries no world of its own for %s" % (sys.argv[1], s["map"]["id"], sys.argv[2], sys.argv[2]))
EOF

  # ---- 2. the plan, the scene the game builds, and what the index needs to name each object's source
  RUN=$MAP-$(date +%Y%m%d-%H%M%S)
  WORK=$(mktemp -d)
  trap 'rm -rf "$WORK"' EXIT
  python3 "$HERE/plan.py" "$REPO/content/maps/$MAP.json" "$WORK" --mode "$MODE" --map "$MAP" "${PLAN_ARGS[@]}" >&2
  cp "$SHIP_HOME/scenes/$SCENE.json" "$WORK/scene.json"
  cp "$SHIP_HOME/tree/unreal/Cyberlane/Build/scenes/$SCENE.json" "$WORK/staging.json"
  python3 - "$SHIP_HOME/dump/models" "$SHIP_HOME/tree/art" "$WORK/assets.json" <<'EOF'
import json, os, sys
models, art, out = sys.argv[1:4]
table = {}
for f in sorted(os.listdir(models)):
    p = os.path.join(models, f)
    if os.path.islink(p):
        table[f[:-4]] = "art/" + os.path.relpath(os.path.realpath(p), os.path.realpath(art))
    else:
        table[f[:-4]] = "Build/dump_scene.ts (cut from the map's grid)"
json.dump(table, open(out, "w"), indent=1)
EOF
  git -C "$SHIP_HOME/tree" log -1 --format='%H %cI %s' > "$WORK/commit.txt"
  on_host "mkdir -p $REL/mapshot/$RUN $REL/mapshot/tools"
  rsync -a "$WORK/" "$AT$REL/mapshot/$RUN/"
  rsync -a "$HERE/run.sh" "$HERE/views.py" "$HERE/index.py" "$AT$REL/mapshot/tools/"

  # ---- 3. the run on the build machine, detached: this script may be stopped and the run fetched later (--fetch <run>)
  remote "cd \$U/mapshot/$RUN && setsid -f bash \$U/mapshot/tools/run.sh \$U/mapshot/$RUN \$U/package \$U/mapshot/$RUN/scene.json > run.log 2>&1 < /dev/null
    for i in \$(seq 1 20); do [ -s run.pid ] && break; sleep 0.5; done; echo started \$(cat run.pid)" >&2
  log "run $RUN on the build machine ($(grep -cE '^(top|match) ' "$WORK/plan.txt") tiles); its log there: $REL/mapshot/$RUN/run.log"
  FETCH=$RUN
fi

# ---- 4. wait for the run, then fetch what it made
RUN=$FETCH
while remote "[ ! -f \$U/mapshot/$RUN/status ] && kill -0 \$(cat \$U/mapshot/$RUN/run.pid) 2>/dev/null"; do
  sleep 60
  remote "grep -ah 'CYBERLANE mapshot: tile' \$U/mapshot/$RUN/game-*.log 2>/dev/null | tail -1 | sed 's/.*CYBERLANE mapshot: //' | cut -c1-160" >&2 || true
done
remote "cat \$U/mapshot/$RUN/run.log" >&2 || true
mkdir -p "$OUT/tiles" "$OUT/logs" "$OUT/thumbs"
rsync -a "$AT$REL/mapshot/$RUN/jpg/" "$OUT/tiles/"
rsync -a "$AT$REL/mapshot/$RUN/thumbs/" "$OUT/thumbs/"
rsync -a --include "$MAP-top*.jpg" --include 'frame.json' --include 'tiles.json' --include 'plan.txt' --include 'commit.txt' --exclude '*' "$AT$REL/mapshot/$RUN/" "$OUT/"
rsync -a "$AT$REL/mapshot/$RUN/index/" "$OUT/" 2>/dev/null || log "no index (the game wrote no objects.json)"
rsync -a --include '*.log' --exclude '*' "$AT$REL/mapshot/$RUN/" "$OUT/logs/"
echo "$RUN" > "$OUT/run.txt"
python3 "$HERE/sheet.py" "$OUT" >&2 || log "no overview pictures"
status=$(remote "cat \$U/mapshot/$RUN/status" 2>/dev/null || echo 1)
log "run $RUN: status $status; pictures in $OUT"
exit "$status"
