#!/usr/bin/env bash
# Proves the connected match of a delivery on the machine it runs on, the way the launcher starts it, without a
# window: the match server the launcher would start (its SERVER line, or CYBERLANE_SERVER), the game offscreen with
# -CyberlaneServer, a script of inputs (Enter in the menu, loading, the common start, one right click beside the own
# Operative), one still, and everything ended again. Nothing opens on a screen, nothing is left running, the game's
# settings and logs go to <out dir>/config, never to the player's.
#
#   connect.sh <delivery directory> <out dir> [width height]
#
# Result: <out>/game.log, <out>/server.log, <out>/play-moved.png (and -start, -loading), and the verdict: exit 0
# only if the log shows the real client, the screens Home, Loading, Match in order, and the own Operative at another
# place three seconds after the click. The whole run is killed after CYBERLANE_CONNECT_TIMEOUT seconds (60).
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
[ -f "$HERE/../machines.sh" ] && . "$HERE/../machines.sh"
DIR=$(cd "$1" && pwd); OUT=$2; W=${3:-3840}; H=${4:-2560}
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
LIMIT=${CYBERLANE_CONNECT_TIMEOUT:-60}
SERVER=${CYBERLANE_SERVER:-$(sed -n 's/^SERVER=\([a-z]*\)$/\1/p' "$DIR/cyberlane" | head -1)}
TS_PLAY=${CYBERLANE_TS_PLAY:-$HOME/Games/cyberlane-typescript}
if [ -n "${CYBERLANE_SCENE:-}" ]; then SCENE=$CYBERLANE_SCENE
elif [ -f "$DIR/Scenes/district.json" ]; then SCENE='{map}'
else SCENE=$(sed -n 's/^ *"scene": *"\([^"]*\)".*/\1/p' "$DIR/ship.json" | head -1); SCENE=${SCENE:-live}; fi
[ -x "$DIR/Game/Cyberlane.sh" ] || { echo "connect: no game in $DIR"; exit 1; }

RUN=()
if [ -e /etc/NIXOS ]; then
  for fhs in "${CYBERLANE_FHS:-}" "$(command -v steam-run 2>/dev/null)"; do
    if [ -n "$fhs" ] && [ -x "$fhs" ]; then
      case "$fhs" in *steam-run) RUN=("$fhs");; *) RUN=("$fhs" -c 'exec "$0" "$@"');; esac
      break
    fi
  done
  [ ${#RUN[@]} -gt 0 ] || { echo "connect: NixOS without an FHS environment"; exit 1; }
fi
SHADER_CACHE=${XDG_CACHE_HOME:-$HOME/.cache}/cyberlane/shaders
mkdir -p "$SHADER_CACHE"
export __GL_SHADER_DISK_CACHE=1 __GL_SHADER_DISK_CACHE_PATH="$SHADER_CACHE" __GL_SHADER_DISK_CACHE_SIZE=10737418240 \
  __GL_SHADER_DISK_CACHE_SKIP_CLEANUP=1 MESA_SHADER_CACHE_DIR="$SHADER_CACHE" MESA_SHADER_CACHE_MAX_SIZE=10G

port_free() { ! ss -Hltn "sport = :$1" 2>/dev/null | grep -q .; }
PORT=8797
while ! port_free "$PORT"; do PORT=$((PORT + 1)); [ "$PORT" -lt 8830 ] || { echo "connect: no free port"; exit 1; }; done
case "$SERVER" in
  typescript) SERVER_CMD=("$(command -v node || echo /run/current-system/sw/bin/node)" "$TS_PLAY/packages/server/src/main.ts" --port "$PORT" --host 127.0.0.1 --log-dir "$OUT/matches") ;;
  native) export CL_CONTENT="$DIR/Game/Cyberlane/Content/Data/content"; SERVER_CMD=("${RUN[@]}" "$DIR/Server/cyberlane-server" --port "$PORT" --host 127.0.0.1 --log-dir "$OUT/matches") ;;
  *) echo "connect: unknown server '$SERVER'"; exit 1 ;;
esac

SERVER_PID=""
stop_server() {  # by the process group this script started, never by a pattern
  [ -n "$SERVER_PID" ] || return 0
  kill -TERM -- "-$SERVER_PID" 2>/dev/null
  for _ in 1 2 3 4 5 6; do kill -0 "$SERVER_PID" 2>/dev/null || break; sleep 0.5; done
  kill -KILL -- "-$SERVER_PID" 2>/dev/null
  SERVER_PID=""
}
trap stop_server EXIT
setsid "${SERVER_CMD[@]}" >"$OUT/server.log" 2>&1 &
SERVER_PID=$!
for _ in $(seq 1 60); do port_free "$PORT" || break; kill -0 "$SERVER_PID" 2>/dev/null || { echo "connect: the $SERVER server ended at its start: $(tail -3 "$OUT/server.log" | tr '\n' ' ')"; exit 1; }; sleep 0.25; done
port_free "$PORT" && { echo "connect: the $SERVER server does not listen on $PORT"; exit 1; }

cat >"$OUT/first-move.input" <<'E'
0.0 wait home
1.0 key Enter tap
0.0 wait loading
0.5 shot loading
0.0 wait match
1.5 say at the start
1.6 shot start
2.4 beside 6 3
2.6 key RightMouseButton tap
5.6 say three seconds after the click
5.7 shot moved
6.3 quit
E
rm -rf "$OUT/config" "$OUT"/play-*.png
t0=$(date +%s)
env -u WAYLAND_DISPLAY -u DISPLAY SDL_VIDEODRIVER=offscreen XDG_CONFIG_HOME="$OUT/config" \
  timeout -k 5 "$LIMIT" "${RUN[@]}" "$DIR/Game/Cyberlane.sh" -RenderOffscreen -windowed -ResX="$W" -ResY="$H" -ForceRes \
  -CyberlaneScene="$DIR/Scenes/$SCENE.json" -CyberlaneServer="ws://127.0.0.1:$PORT/ws" \
  -CyberlaneInput="$OUT/first-move.input" -CyberlaneShot="$OUT/play.png" -CyberlaneLogIntents \
  -nosound -unattended -nosplash -stdout >"$OUT/game.log" 2>&1
rc=$?
stop_server
echo "connect: $SERVER server on $PORT, the game ran $(( $(date +%s) - t0 )) s and ended with $rc$([ "$rc" = 124 ] && echo ' (killed by the time limit)')"
grep -E "CYBERLANE (client|screen|script|intent (QuickPlay|MoveTo))|CYBERLANE flow: (world|ready)" "$OUT/game.log" | grep -v "still /" | sed 's/^\[[^]]*\]\[[ 0-9]*\]//' | cut -c1-200
ok=1
grep -q "CYBERLANE client: native/client" "$OUT/game.log" || { echo "connect: the game did not run the real client"; ok=0; }
for step in "Loading" "Loading -> Match"; do grep -q "CYBERLANE screen .*$step" "$OUT/game.log" || { echo "connect: no screen change '$step'"; ok=0; }; done
at() { grep "CYBERLANE script: $1" "$OUT/game.log" | sed -n 's/.*own Operative [0-9-]* at \([0-9.]*\/[0-9.]*\),.*/\1/p' | head -1; }
a=$(at "at the start"); b=$(at "three seconds")
if [ -z "$a" ] || [ -z "$b" ] || [ "$a" = "$b" ] || [ "$a" = "0.00/0.00" ]; then echo "connect: the own Operative did not move (start '$a', after the click '$b')"; ok=0; else echo "connect: the own Operative went from $a to $b"; fi
[ -f "$OUT/play-moved.png" ] || { echo "connect: no still"; ok=0; }
[ "$ok" = 1 ] && [ "$rc" = 0 ] && echo "connect: passed"
[ "$ok" = 1 ] && [ "$rc" = 0 ]
