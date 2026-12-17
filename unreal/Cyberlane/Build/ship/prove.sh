#!/usr/bin/env bash
# Proves that a packaged game starts and draws on the machine it runs on: one start without a window (Unreal renders
# offscreen on the graphics card), one still of the delivered scene written to a file, and the game ends by itself.
#
#   prove.sh <delivery or package directory> <out dir> [width height]
#
# The directory is either a delivery (Game/Cyberlane.sh, Scenes/) or a bare package (Cyberlane.sh) with the scenes
# given by CYBERLANE_SCENES. Nothing opens on a screen, the run is killed after CYBERLANE_PROVE_TIMEOUT seconds (60),
# and the game's settings and logs go to <out dir>/config, never to the player's. Result: <out>/still.png,
# <out>/still.jpg, <out>/game.log, and the verdict of still_check.py; exit 0 only if everything held.
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
# Local knowledge of the machines (CYBERLANE_FHS, CYBERLANE_BUILD_PYTHON), when this runs from a checkout.
[ -f "$HERE/../machines.sh" ] && . "$HERE/../machines.sh"
DIR=$(cd "$1" && pwd); OUT=$2; W=${3:-3840}; H=${4:-2560}
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
SCENE=${CYBERLANE_SCENE:-$(sed -n 's/^ *"scene": *"\([^"]*\)".*/\1/p' "$1/ship.json" 2>/dev/null | head -1)}
SCENE=${SCENE:-lane-base}
LIMIT=${CYBERLANE_PROVE_TIMEOUT:-60}
WARMUP=${CYBERLANE_PROVE_WARMUP:-12}

if [ -x "$DIR/Game/Cyberlane.sh" ]; then GAME=$DIR/Game/Cyberlane.sh; SCENES=$DIR/Scenes
else GAME=$DIR/Cyberlane.sh; SCENES=${CYBERLANE_SCENES:-$DIR/Scenes}; fi
[ -x "$GAME" ] || { echo "prove: no Cyberlane.sh in $DIR"; exit 1; }
[ -f "$SCENES/$SCENE.json" ] || { echo "prove: no scene $SCENES/$SCENE.json"; exit 1; }

RUN=()
if [ -e /etc/NIXOS ]; then
  for fhs in "${CYBERLANE_FHS:-}" "$(command -v steam-run 2>/dev/null)"; do
    if [ -n "$fhs" ] && [ -x "$fhs" ]; then
      case "$fhs" in *steam-run) RUN=("$fhs");; *) RUN=("$fhs" -c 'exec "$0" "$@"');; esac
      break
    fi
  done
  [ ${#RUN[@]} -gt 0 ] || { echo "prove: NixOS without an FHS environment (CYBERLANE_FHS or steam-run)"; exit 1; }
fi

# The same cache of compiled shaders as the launcher's (launcher/cyberlane): the proof warms it for the player.
SHADER_CACHE=${XDG_CACHE_HOME:-$HOME/.cache}/cyberlane/shaders
mkdir -p "$SHADER_CACHE"
export __GL_SHADER_DISK_CACHE=1 __GL_SHADER_DISK_CACHE_PATH="$SHADER_CACHE" __GL_SHADER_DISK_CACHE_SIZE=10737418240 \
  __GL_SHADER_DISK_CACHE_SKIP_CLEANUP=1 MESA_SHADER_CACHE_DIR="$SHADER_CACHE" MESA_SHADER_CACHE_MAX_SIZE=10G

# A delivered recorded match is part of what the launcher starts, so the proof plays it too (some minutes in).
REPLAY=(); REPLAY_FILE=${CYBERLANE_REPLAY:-$DIR/Replays/default.replay.jsonl}
if [ -f "$REPLAY_FILE" ]; then
  REPLAY=(-CyberlaneReplay="$REPLAY_FILE" -CyberlaneReplayAt="${CYBERLANE_PROVE_REPLAY_AT:-240}")
fi

# A graphics device the driver takes away (seen at a match's start while other programs load the card) is not a
# fault of the delivery: the game is started once more, as the launcher does, and the proof says so.
# On a shared build machine (CYBERLANE_SHARED_MACHINE names its Build/shared_machine.sh; package.sh sets it on the
# build machine) every start first waits for room on the card (CYBERLANE_PROVE_CARD_MB, 12000), and a start that the
# shared machine killed (a full card or memory, a lost device, the time limit while it stalled) is repeated, up to
# CYBERLANE_PROVE_TRIES starts (4 there, 2 here). The log of every repeated start is kept (game-try<n>.log).
SHARED=${CYBERLANE_SHARED_MACHINE:-}
[ -n "$SHARED" ] && [ ! -f "$SHARED" ] && SHARED=""
TRIES=${CYBERLANE_PROVE_TRIES:-$([ -n "$SHARED" ] && echo 4 || echo 2)}
# No core files on a shared machine: the game writes its call stack into its log, and a core of several GB written
# while memory is full only makes the next start fail.
[ -n "$SHARED" ] && { ulimit -S -c 0 2>/dev/null; ulimit -H -c 0 2>/dev/null; }
rm -f "$OUT"/game-try*.log
for attempt in $(seq 1 "$TRIES"); do
  [ -n "$SHARED" ] && bash "$SHARED" room "${CYBERLANE_PROVE_CARD_MB:-12000}" "${CYBERLANE_PROVE_MEMORY_MB:-8000}"
  rm -rf "$OUT/config" "$OUT/still.png" "$OUT/still.jpg"
  t0=$(date +%s%N)
  env -u WAYLAND_DISPLAY -u DISPLAY SDL_VIDEODRIVER=offscreen XDG_CONFIG_HOME="$OUT/config" \
    timeout -k 5 "$LIMIT" "${RUN[@]}" "$GAME" -RenderOffscreen -windowed -ResX="$W" -ResY="$H" -ForceRes \
    -CyberlaneScene="$SCENES/$SCENE.json" "${REPLAY[@]}" -CyberlaneShot="$OUT/still.png" -CyberlaneWarmup="$WARMUP" \
    -nosound -unattended -nosplash -stdout >"$OUT/game.log" 2>&1
  rc=$?
  tenths=$(( ($(date +%s%N) - t0) / 100000000 ))
  [ "$rc" != 0 ] && [ "$attempt" -lt "$TRIES" ] || break
  if grep -aqE 'VK_ERROR_DEVICE_LOST|DeviceLost|GPU crashed|device (was |has been )?lost' "$OUT/game.log"; then
    cp "$OUT/game.log" "$OUT/game-device-lost.log"; cp "$OUT/game.log" "$OUT/game-try$attempt.log"
    echo "prove: the graphics device was lost after $((tenths / 10)) s; the game starts once more (log kept: game-device-lost.log)"
    continue
  fi
  if [ -n "$SHARED" ] && why=$(bash "$SHARED" blame "$OUT/game.log" "$rc"); then
    cp "$OUT/game.log" "$OUT/game-try$attempt.log"
    echo "prove: start $attempt ended after $((tenths / 10)) s with $rc, $why; the game starts once more (log kept: game-try$attempt.log)"
    sleep 30
    continue
  fi
  break
done
printf 'prove: the game ran %d.%d s and ended with %s%s\n' $((tenths / 10)) $((tenths % 10)) "$rc" "$([ "$rc" = 124 ] && echo ' (killed by the time limit)')"
# Pillow is needed; CYBERLANE_PROVE_PYTHON names a Python that has it when the system's has not.
PY=${CYBERLANE_PROVE_PYTHON:-python3}
"$PY" "$HERE/still_check.py" "$OUT/still.png" "$OUT/game.log" "$W" "$H" "$OUT/still.jpg"
check=$?
[ "$rc" = 0 ] && [ "$check" = 0 ]
