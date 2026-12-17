#!/usr/bin/env bash
# A whole match in the local network between a Windows PC and a Linux machine. The Windows PC runs
# the installed game C:\Games\Cyberlane on its screen, started by prove.ps1 in the desktop of the user signed in
# there. The Linux delivery (cyberlane, Game/, Server/, Scenes/) starts through its own launcher without a window
# (CYBERLANE_OFFSCREEN=1, 3840 x 2560, interface scale 2). Either side hosts; the guest joins from its list of games
# or by the typed address. Each side plays an input script (pair_script.py writes whole matches; any script with the
# placeholders @ADDRESS@, @FIELD@ and @GAME@ does).
#
#   pair.sh <win|linux> <linux: local | ssh name> <linux delivery> <host.input> <guest.input> <out dir>
#           the first word says who hosts
#
# The Linux side's settings live beside the delivery (<delivery>.data), never in a player's; its state and logs go to
# <delivery>.pair/. With `local`, nothing opens on the Linux screen. The run stops if OBS or the installed game
# is running. Set CYBERLANE_LOCAL_GUARD in the environment or machines.env to a command line to run before a local
# match. A non-zero exit status refuses the match (exit 3). Every process is ended by the pid this script kept.
#
# CYBERLANE_WIN_HOST (the PC's ssh name), CYBERLANE_WIN_COPY (ship: where prove.ps1 lies), CYBERLANE_PAIR_LIMIT (seconds
# a side may run, default 1200), CYBERLANE_WIN_EXTRA and CYBERLANE_LINUX_EXTRA (more game arguments, for example
# -nosound; without it the Windows game plays through the PC's speakers and the Linux game writes its sound to
# <state>/offscreen-sound.raw), CYBERLANE_LINUX_WINDOWED (a directory on the Linux machine with nested.sh and
# windowed_session.sh: the Linux game in a real window on a virtual desktop), CYBERLANE_LAN_PORT (another port than
# 8777 for the Linux side, as its launcher takes it), CYBERLANE_WIN_SCREEN (0: the Windows game without a window), CYBERLANE_LAN_FIELD (the pixel of the address field, "581 2014").
# Result: <out>/<win|linux>/ with the game's log, the hosted server's log and matches, the stills as JPEG.
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
[ $# -eq 6 ] || { sed -n 2,23p "$0"; exit 2; }
HOSTS=$1; LINUX=$2; LDIR=$3; HSCRIPT=$4; GSCRIPT=$5; OUT=$6
. "$HERE/../../machines.sh"
WIN=${CYBERLANE_WIN_HOST:?name the Windows machine in CYBERLANE_WIN_HOST (Build/machines.env.example)}
WBUILD="C:\\cyberlane\\copies\\${CYBERLANE_WIN_COPY:-ship}\\build"
WPROOF='C:\cyberlane\proof'
FIELD=${CYBERLANE_LAN_FIELD:-581 2014}
LIMIT=${CYBERLANE_PAIR_LIMIT:-1200}
# On the PC's screen, in the desktop of the user signed in there; CYBERLANE_WIN_SCREEN=0: without a window, from the
# ssh session (nobody needs to be signed in; prove.ps1 then starts the game with -nosound).
WSCREEN=-OnScreen; [ "${CYBERLANE_WIN_SCREEN:-1}" = 0 ] && WSCREEN="-Size 3840x2560"
WORK="$LDIR.pair"
LLOG="$LDIR/Game/Cyberlane/Saved/Logs/Cyberlane.log"
say() { echo "$(date +%H:%M:%S) pair: $*"; }

on() { local host=$1; shift; if [ "$host" = local ]; then bash -s <<<"$*"; else ssh -o BatchMode=yes "$host" bash -s <<<"$*"; fi; }
at() { if [ "$1" = local ]; then echo "$2"; else echo "$1:$2"; fi; }
wps() {  # PowerShell on the PC, the script given as text (encoded, so that no quoting is involved)
  local enc
  enc=$(printf '%s' "\$ProgressPreference='SilentlyContinue'; $1" | iconv -f UTF-8 -t UTF-16LE | base64 -w0)
  ssh -o BatchMode=yes "$WIN" "powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -EncodedCommand $enc"
}

# ---- before a local match ------------------------------------------------------------------------------------------
if [ "$LINUX" = local ]; then
  if [ -n "${CYBERLANE_LOCAL_GUARD:-}" ] && ! bash -c "$CYBERLANE_LOCAL_GUARD"; then
    say "the local guard refused the run"
    exit 3
  fi
  pgrep -x obs >/dev/null && { say "OBS runs; nothing starts here"; exit 3; }
  pid=$(cat "${XDG_STATE_HOME:-$HOME/.local/state}/cyberlane/game.pid" 2>/dev/null)
  [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null && { say "the installed game runs (process $pid); nothing starts here"; exit 3; }
fi

# ---- the two sides -------------------------------------------------------------------------------------------------
mkdir -p "$OUT"; TMP=$(mktemp -d)
WPID=""
win_start() {  # win_start <input script>: prove.ps1 in the background of this script, its pid in WPID
  wps "New-Item -ItemType Directory -Force '$WPROOF' | Out-Null; if (Test-Path '$WPROOF\\pair\\game.log') { Remove-Item '$WPROOF\\pair\\game.log' }" >/dev/null
  scp -q "$1" "$WIN:C:/cyberlane/proof/pair.input"
  ssh -o BatchMode=yes "$WIN" "powershell -NoProfile -ExecutionPolicy Bypass -File $WBUILD\\prove.ps1 -Out $WPROOF\\pair -Mode script $WSCREEN -InputFile $WPROOF\\pair.input -Limit $LIMIT ${CYBERLANE_WIN_EXTRA:+-Extra '$CYBERLANE_WIN_EXTRA'}" >"$OUT/win-prove.log" 2>&1 &
  WPID=$!
}
win_said() {  # win_said <text> <seconds>: waits until the Windows game's log holds the text; prints the line
  local i line
  for i in $(seq 1 $(($2 / 3))); do
    line=$(wps "if (Test-Path '$WPROOF\\pair\\game.log') { (Select-String -Path '$WPROOF\\pair\\game.log' -SimpleMatch '$1' | Select-Object -First 1).Line }" 2>/dev/null | tr -d '\r')
    [ -n "$line" ] && { echo "$line"; return 0; }
    kill -0 "$WPID" 2>/dev/null || return 1
    sleep 3
  done
  return 1
}
LPID=""; LSTATE="$WORK/state/cyberlane"
linux_start() {  # linux_start <input script>: the launcher without a window; its pid in LPID
  on "$LINUX" "rm -rf '$WORK'; mkdir -p '$WORK/state' '$LDIR.data'; rm -f '$LLOG'"
  rsync -a "$1" "$(at "$LINUX" "$WORK/play.input")"
  if [ -n "${CYBERLANE_LINUX_WINDOWED:-}" ]; then
    # CYBERLANE_LINUX_WINDOWED names a directory on the Linux machine with this folder's windowed_session.sh
    # and a runner named nested.sh. The runner starts a desktop session without a screen and runs the session
    # script it is given with TRIAL_OUT set. A game without a window lost its graphics device at far camera jumps.
    LPID=$(on "$LINUX" "cd '$WORK'; CYBERLANE_LAN_PORT='${CYBERLANE_LAN_PORT:-}' WINDOWED_LIMIT=$LIMIT WINDOWED_DELIVERY='$LDIR' WINDOWED_INPUT='$WORK/play.input' \
      WINDOWED_ARGS='-CyberlaneShot=$WORK/play.png -CyberlaneLogIntents ${CYBERLANE_LINUX_EXTRA:-}' \
      nohup bash '$CYBERLANE_LINUX_WINDOWED/nested.sh' '$WORK/nested' '$CYBERLANE_LINUX_WINDOWED/windowed_session.sh' >'$WORK/start.log' 2>&1 </dev/null & echo \$!")
    LSTATE="$WORK/nested/state/cyberlane"
    return
  fi
  LPID=$(on "$LINUX" "cd '$WORK'; CYBERLANE_OFFSCREEN=1 CYBERLANE_UI_SCALE=2 CYBERLANE_LAN_PORT='${CYBERLANE_LAN_PORT:-}' XDG_STATE_HOME='$WORK/state' XDG_DATA_HOME='$LDIR.data' \
    nohup '$LDIR/cyberlane' -CyberlaneInput='$WORK/play.input' -CyberlaneShot='$WORK/play.png' -CyberlaneLogIntents -unattended -nosplash ${CYBERLANE_LINUX_EXTRA:-} \
    >'$WORK/start.log' 2>&1 </dev/null & echo \$!")
}
linux_said() {  # linux_said <text> <seconds>
  local i line
  for i in $(seq 1 "$2"); do
    line=$(on "$LINUX" "grep -a -m1 -F '$1' '$LLOG' 2>/dev/null")
    [ -n "$line" ] && { echo "$line"; return 0; }
    on "$LINUX" "kill -0 $LPID 2>/dev/null" || return 1
    sleep 1
  done
  return 1
}
linux_end() {  # linux_end <seconds>: waits for the launcher's end; ends it and what descends from it after that
  local i
  for i in $(seq 1 $(($1 / 2))); do on "$LINUX" "kill -0 $LPID 2>/dev/null" || return 0; sleep 2; done
  say "the launcher $LPID on $LINUX did not end in time; ending it"
  on "$LINUX" "family() { local c; echo \$1; for c in \$(ps -o pid= --ppid \$1); do family \$c; done; }
    all=\$(family $LPID); kill -TERM \$all 2>/dev/null; sleep 8; kill -KILL \$all 2>/dev/null; true"
  return 1
}
jpegs() {
  local f
  for f in "$1"/play-*.png; do
    [ -f "$f" ] || continue
    python3 -I -c "import sys; from PIL import Image; Image.open(sys.argv[1]).convert('RGB').save(sys.argv[2], quality=88)" "$f" "${f%.png}.jpg" && rm -f "$f"
  done
}
fetch() {
  mkdir -p "$OUT/win" "$OUT/linux"
  scp -q "$WIN:C:/cyberlane/proof/pair/game.log" "$OUT/win/game.log" 2>/dev/null || true
  scp -q "$WIN:C:/cyberlane/proof/pair/frames.tsv" "$OUT/win/frames.tsv" 2>/dev/null || true
  scp -q "$WIN:C:/cyberlane/proof/pair/user/Saved/Logs/lan-server.log" "$OUT/win/lan-server.log" 2>/dev/null || true
  scp -q -r "$WIN:C:/cyberlane/proof/pair/user/Saved/Logs/lan-matches" "$OUT/win/" 2>/dev/null || true
  scp -q "$WIN:C:/cyberlane/proof/pair/play-*.png" "$OUT/win/" 2>/dev/null || true
  scp -q "$WIN:C:/cyberlane/proof/pair/*.wav" "$OUT/win/" 2>/dev/null || true
  mv "$OUT/win-prove.log" "$OUT/win/prove.log" 2>/dev/null || true
  rsync -a "$(at "$LINUX" "$LLOG")" "$OUT/linux/game.log" 2>/dev/null || true
  rsync -a "$(at "$LINUX" "$LSTATE/")" --include 'launcher.log' --include 'server.log' --include 'lan-server.log' --include 'lan-matches/***' --include 'crash-*.log' --exclude '*' "$OUT/linux/" 2>/dev/null || true
  rsync -a "$(at "$LINUX" "$WORK/")" --include 'play-*.png' --include 'start.log' --exclude '*' "$OUT/linux/" 2>/dev/null || true
  jpegs "$OUT/win"; jpegs "$OUT/linux"
}
digest() {
  echo "--- $1"
  grep -a -E "CYBERLANE (client|server|screen|script: (lan|press|typed|[0-9]+ humans|game heard)|intent (Lan[HJL]|Room))|Fatal|VkResult|Unhandled|Assertion failed" "$OUT/$1/game.log" \
    | sed 's/^\[[^]]*\]\[[ 0-9]*\]//; s/Log[A-Za-z]*: Display: //' | tr -d '\r' | cut -c1-220
}
fill() {  # fill <script> <address> <game label>: the guest's script with its placeholders filled in
  sed "s|@ADDRESS@|$2|; s|@FIELD@|$FIELD|; s|@GAME@|$3|" "$1" >"$TMP/guest.input"
}
label() { echo "Join ${1:-Player} · ${CYBERLANE_LAN_LINE:-4 vs 4 · District · 1/8 players}"; }

hrc=1; grc=1
case "$HOSTS" in
  win)
    win_start "$HSCRIPT"
    say "the Windows game starts as the host (local process $WPID)"
    line=$(win_said "CYBERLANE script: lan hosting" 300) || { say "the PC is not hosting after 300 s"; kill "$WPID" 2>/dev/null; fetch; digest win; exit 1; }
    ADDRESS=$(sed -n 's/.*address "\([0-9.:]*\)".*/\1/p' <<<"$line")
    say "the host's address is $ADDRESS"
    fill "$GSCRIPT" "$ADDRESS" "$(label "${CYBERLANE_WIN_NAME:-Player}")"
    linux_start "$TMP/guest.input"
    say "the Linux game starts as the guest (launcher $LPID on $LINUX)"
    wait "$WPID"; hrc=$?
    linux_end 120; grc=$? ;;
  linux)
    linux_start "$HSCRIPT"
    say "the Linux game starts as the host (launcher $LPID on $LINUX)"
    line=$(linux_said "CYBERLANE script: lan hosting" 300) || { say "the Linux game is not hosting after 300 s"; linux_end 2; fetch; digest linux; exit 1; }
    ADDRESS=$(sed -n 's/.*address "\([0-9.:]*\)".*/\1/p' <<<"$line")
    NAME=$(on "$LINUX" "sed -n 's/.*\"cyberlane.name\": *\"\([^\"]*\)\".*/\1/p' '$LDIR.data/cyberlane/User/client.json' '$WORK/nested/data/cyberlane/User/client.json' 2>/dev/null | head -1")
    say "the host's address is $ADDRESS, its player is called ${NAME:-Player}"
    fill "$GSCRIPT" "$ADDRESS" "$(label "$NAME")"
    win_start "$TMP/guest.input"
    say "the Windows game starts as the guest (local process $WPID)"
    linux_end "$LIMIT"; hrc=$?
    wait "$WPID"; grc=$? ;;
  *) sed -n 2,23p "$0"; exit 2 ;;
esac
fetch
digest win; digest linux
rm -rf "$TMP"
say "host exit $hrc, guest exit $grc"
[ "$hrc" = 0 ] && [ "$grc" = 0 ]
