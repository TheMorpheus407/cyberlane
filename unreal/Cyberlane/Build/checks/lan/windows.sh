#!/usr/bin/env bash
# A game in the local network between the Windows machine (the PC) and a Linux machine, the companion of run.sh (which
# drives two Linux deliveries). The Windows side is the installed game (C:\Games\Cyberlane), started by prove.ps1 in
# the desktop of the user signed in there, on the PC's screen; the Linux side is a delivery started by its launcher
# without a window, as run.sh starts it. Every process is ended by the pid this script kept.
#
#   windows.sh host <linux ssh> <linux delivery> <out dir>
#       The Windows game hosts on the usual port 8777 (host.input); the Linux game types its address, joins, both
#       play one match, each walks once, the host leaves (guest.input). Proves the PC's firewall rule for TCP 8777.
#   windows.sh list <linux ssh> <linux delivery> <out dir>
#       The Linux game hosts from its menu (list-host.input); the Windows game hears the game in the network, shows
#       it in its list, joins from the list, sits in the host's room and is sent home when the host ends the game
#       (list.input). Proves the PC's firewall rule for UDP 8777. The Linux game hosts on CYBERLANE_LAN_LINUX_PORT
#       (default 1750, for a Linux machine whose firewall does not let 8777 in) and its server announces on the usual
#       UDP port 8777 all the same: for that the delivery's Server/cyberlane-server must be the wrapper this check documents
#       (it changes --announce-port when CYBERLANE_ANNOUNCE_USUAL is set and starts cyberlane-server.real).
#
# CYBERLANE_WIN_HOST (the PC's ssh name), CYBERLANE_WIN_COPY (ship: where prove.ps1 lies, C:\cyberlane\copies\<name>\build).
# Result: <out>/<side>/ with each game's log, the hosted server's log and the stills as JPEG.
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
. "$HERE/../../machines.sh"
MODE=$1; shift
WIN=${CYBERLANE_WIN_HOST:?name the Windows machine in CYBERLANE_WIN_HOST (Build/machines.env.example)}
WBUILD="C:\\cyberlane\\copies\\${CYBERLANE_WIN_COPY:-ship}\\build"
WPROOF='C:\cyberlane\proof'
FIELD=${CYBERLANE_LAN_FIELD:-2700 270}
LIMIT=${CYBERLANE_LAN_TIMEOUT:-420}

wps() {  # PowerShell on the PC, the script given as text (encoded, so that no quoting is involved)
  local enc
  enc=$(printf '%s' "\$ProgressPreference='SilentlyContinue'; $1" | iconv -f UTF-8 -t UTF-16LE | base64 -w0)
  ssh -o BatchMode=yes "$WIN" "powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -EncodedCommand $enc"
}
# win_start <name> <input script> [extra game arguments]: prove.ps1 in the background of this script; its pid here
# in WPID (set, not printed: a process started inside $(...) could not be waited for).
win_start() {
  local name=$1 script=$2 extra=${3:-}
  wps "New-Item -ItemType Directory -Force '$WPROOF' | Out-Null" >/dev/null
  scp -q "$script" "$WIN:C:/cyberlane/proof/$name.input"
  ssh -o BatchMode=yes "$WIN" "powershell -NoProfile -ExecutionPolicy Bypass -File $WBUILD\\prove.ps1 -Out $WPROOF\\$name -Mode script -OnScreen -InputFile $WPROOF\\$name.input -Limit $LIMIT ${extra:+-Extra '$extra'}" >"$OUT/$name-prove.log" 2>&1 &
  WPID=$!
}
win_said() {  # win_said <name> <text> <seconds>: waits until the Windows game's log holds the text; prints the line
  local name=$1 text=$2 limit=$3 i line
  for i in $(seq 1 $((limit / 3))); do
    line=$(wps "if (Test-Path '$WPROOF\\$name\\game.log') { (Select-String -Path '$WPROOF\\$name\\game.log' -SimpleMatch '$text' | Select-Object -First 1).Line }" 2>/dev/null | tr -d '\r')
    [ -n "$line" ] && { echo "$line"; return 0; }
    sleep 3
  done
  return 1
}
jpegs() {  # the stills of a directory as JPEG
  local f
  for f in "$1"/play-*.png; do
    [ -f "$f" ] || continue
    python3 -c "import sys; from PIL import Image; Image.open(sys.argv[1]).convert('RGB').save(sys.argv[2], quality=88)" "$f" "${f%.png}.jpg" && rm -f "$f"
  done
}
win_fetch() {  # win_fetch <name> <name in out>: the Windows side's log, the hosted server's log and the stills
  local name=$1 out=$OUT/$2
  mkdir -p "$out"
  scp -q "$WIN:C:/cyberlane/proof/$name/game.log" "$out/game.log" 2>/dev/null || true
  scp -q "$WIN:C:/cyberlane/proof/$name/user/Saved/Logs/lan-server.log" "$out/lan-server.log" 2>/dev/null || true
  scp -q "$WIN:C:/cyberlane/proof/$name/play-*.png" "$out/" 2>/dev/null || true
  mv "$OUT/$name-prove.log" "$out/prove.log" 2>/dev/null || true
  jpegs "$out"
}
digest() {
  echo "--- $1"
  grep -a -E "CYBERLANE (client|server|screen|script|intent (Lan[HJL]|Room|Quick|MoveTo))|Fatal|VkResult|Unhandled" "$OUT/$1/game.log" | grep -a -v "still \|own Integrity\|toast\|structures\|slots:\|field's\|units:\|frame lists" \
    | sed 's/^\[[^]]*\]\[[ 0-9]*\]//; s/Log[A-Za-z]*: Display: //' | tr -d '\r' | cut -c1-220
}
on() { local host=$1; shift; ssh -o BatchMode=yes "$host" bash -s <<<"$*"; }
# linux_start <ssh> <delivery> <side> <script file> [environment]: the launcher without a window, as run.sh starts
# it; prints its pid.
linux_start() {
  local host=$1 dir=$2 side=$3 script=$4 env=${5:-} work="$2.lan-check/$3"
  on "$host" "rm -rf '$work'; mkdir -p '$work'; rm -f '$dir/Game/Cyberlane/Saved/Logs/Cyberlane.log'"
  rsync -a "$script" "$host:$work/play.input"
  on "$host" "cd '$work'; CYBERLANE_OFFSCREEN=1 CYBERLANE_UI_SCALE=2 XDG_STATE_HOME='$work/state' XDG_DATA_HOME='$work/data' $env \
    nohup '$dir/cyberlane' -CyberlaneInput='$work/play.input' -CyberlaneShot='$work/play.png' -CyberlaneLogIntents -nosound -unattended -nosplash \
    >'$work/start.log' 2>&1 </dev/null & echo \$!"
}
# linux_end <ssh> <launcher pid> <seconds>: waits for the launcher's end; ends it and what descends from it after that.
linux_end() {
  local host=$1 pid=$2 limit=$3 i
  for i in $(seq 1 $((limit / 2))); do on "$host" "kill -0 $pid 2>/dev/null" || return 0; sleep 2; done
  echo "windows: the launcher $pid on $host did not end in time; ending it"
  on "$host" "family() { local c; echo \$1; for c in \$(ps -o pid= --ppid \$1); do family \$c; done; }
    all=\$(family $pid); kill -TERM \$all 2>/dev/null; sleep 8; kill -KILL \$all 2>/dev/null; true"
  return 1
}
linux_fetch() {  # linux_fetch <ssh> <delivery> <side> <name in out>
  local host=$1 dir=$2 work="$2.lan-check/$3" out=$OUT/$4
  mkdir -p "$out"
  rsync -a "$host:$dir/Game/Cyberlane/Saved/Logs/Cyberlane.log" "$out/game.log" 2>/dev/null || true
  rsync -a "$host:$work/" --include 'play-*.png' --exclude '*' "$out/" 2>/dev/null || true
  jpegs "$out"
}

case "$MODE" in
  host)
    LINUX=$1; LDIR=$2; OUT=$3
    mkdir -p "$OUT"; TMP=$(mktemp -d)
    win_start lan-host "$HERE/host.input"; wpid=$WPID
    echo "windows: the host's proof runs (local process $wpid)"
    line=$(win_said lan-host "CYBERLANE script: lan hosting" 240) || { echo "windows: the PC is not hosting after 240 s"; kill "$wpid" 2>/dev/null; win_fetch lan-host host; digest host; exit 1; }
    ADDRESS=$(sed -n 's/.*address "\([0-9.:]*\)".*/\1/p' <<<"$line")
    echo "windows: the host's address is $ADDRESS"
    sed "s/@ADDRESS@/$ADDRESS/; s/@FIELD@/$FIELD/" "$HERE/guest.input" >"$TMP/guest.input"
    gpid=$(linux_start "$LINUX" "$LDIR" guest "$TMP/guest.input")
    echo "windows: guest launcher $gpid on $LINUX"
    wait "$wpid"; hrc=$?
    linux_end "$LINUX" "$gpid" 90; grc=$?
    win_fetch lan-host host
    linux_fetch "$LINUX" "$LDIR" guest guest
    digest host; digest guest
    echo "--- the host's server (Windows)"; tr -d '\r' <"$OUT/host/lan-server.log" 2>/dev/null
    rm -rf "$TMP"
    echo "windows: host exit $hrc, guest ended in time: $([ "$grc" = 0 ] && echo yes || echo no)"
    [ "$hrc" = 0 ] && [ "$grc" = 0 ] ;;
  list)
    LINUX=$1; LDIR=$2; OUT=$3
    PORT=${CYBERLANE_LAN_LINUX_PORT:-1750}
    mkdir -p "$OUT"; TMP=$(mktemp -d)
    on "$LINUX" "grep -q CYBERLANE_ANNOUNCE_USUAL '$LDIR/Server/cyberlane-server'" || { echo "windows: $LDIR/Server/cyberlane-server is not the announce wrapper (see the head of this script)"; exit 2; }
    lpid=$(linux_start "$LINUX" "$LDIR" linux "$HERE/list-host.input" "CYBERLANE_LAN_PORT=$PORT CYBERLANE_ANNOUNCE_USUAL=1")
    echo "windows: Linux launcher $lpid on $LINUX hosts on port $PORT and announces on UDP 8777"
    # First only listening: the game names what it hears, and the label of the list's row is taken from that.
    printf '0.0 wait home\n0.0 wait games 1\n1.5 shot list-heard\n2.5 quit\n' >"$TMP/hear.input"
    win_start lan-hear "$TMP/hear.input"; wait "$WPID"; rc1=$?
    win_fetch lan-hear hear; digest hear
    HEARD=$(grep -a "CYBERLANE script: game heard" "$OUT/hear/game.log" | head -1 | tr -d '\r')
    echo "windows: $HEARD"
    rc2=1
    if [ -n "$HEARD" ]; then
      NAME=$(sed -n 's/.*game heard: \(.*\) at [0-9.:]* (.*/\1/p' <<<"$HEARD"); LINE=$(sed -n 's/.*game heard: .* at [0-9.:]* (\(.*\))$/\1/p' <<<"$HEARD")
      sed "s|@GAME@|${CYBERLANE_LAN_GAME:-Join $NAME · $LINE}|" "$HERE/list.input" >"$TMP/list.input"
      win_start lan-list "$TMP/list.input"; wait "$WPID"; rc2=$?
      win_fetch lan-list list; digest list
    fi
    linux_end "$LINUX" "$lpid" 60; lrc=$?
    linux_fetch "$LINUX" "$LDIR" linux linux; digest linux
    echo "--- the host's server on $LINUX"
    on "$LINUX" "cat '$LDIR.lan-check/linux/state/cyberlane/lan-server.log'" | tee "$OUT/linux/lan-server.log"
    rm -rf "$TMP"
    echo "windows: heard exit $rc1, joined exit $rc2, the Linux side ended in time: $([ "$lrc" = 0 ] && echo yes || echo no)"
    [ "$rc1" = 0 ] && [ "$rc2" = 0 ] && [ "$lrc" = 0 ] ;;
  *) sed -n 2,18p "$0"; exit 2 ;;
esac
