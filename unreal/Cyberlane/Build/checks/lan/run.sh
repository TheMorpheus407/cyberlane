#!/usr/bin/env bash
# A game in the local network on two machines, the way the delivered launcher starts it, without a window: a delivery
# (cyberlane, Game/, Server/, Scenes/, ship.json) on each machine, started over ssh with CYBERLANE_OFFSCREEN=1 at
# 3840 x 2560 and interface scale 2, each driven by a script of inputs. Nothing opens on a screen; every process is
# ended by the pid this script kept; settings and logs go to a directory beside the delivery, never to a player's.
#
#   run.sh match  <host ssh> <host delivery> <guest ssh> <guest delivery> <out dir>   host.input and guest.input: one
#                                                         room, one match, a move of each seen by the other, the host leaves
#   run.sh list   <host ssh> <host delivery> <guest ssh> <guest delivery> <out dir>   list-host.input and list.input:
#                                                         the guest joins the game it hears in the network
#   run.sh errors <ssh> <delivery> <silent address> <out dir>                         errors.input: every failed join's words
#
# CYBERLANE_LAN_PORT (default 8777) is the port of the hosted game: both machines' firewalls must let it in (TCP on the
# host; UDP on the guest for the list). CYBERLANE_LAN_FIELD is the pixel of the address field in the Local network
# drawer ("2700 270" at 3840 x 2560, scale 2). The host's address is read from the host's own log. Result:
# <out>/<side>/ with the game's log, the launcher's, the hosted server's, and the stills as JPEG; the digest of both
# logs is printed.
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
MODE=$1; shift
PORT=${CYBERLANE_LAN_PORT:-8777}
FIELD=${CYBERLANE_LAN_FIELD:-2700 270}
LIMIT=${CYBERLANE_LAN_TIMEOUT:-420}
# A machine is an ssh name, or `local` for this one.
on() { local host=$1; shift; if [ "$host" = local ]; then bash -s <<<"$*"; else ssh -o BatchMode=yes "$host" bash -s <<<"$*"; fi; }
at() { if [ "$1" = local ]; then echo "$2"; else echo "$1:$2"; fi; }

# start <ssh> <delivery> <side> <script file> [extra game arguments]: the launcher in the background; prints its pid.
start() {
  local host=$1 dir=$2 side=$3 script=$4 extra=${5:-} work
  work="$dir.lan-check/$side"
  # The log of an earlier start must not answer for this one.
  on "$host" "rm -rf '$work'; mkdir -p '$work'; rm -f '$(log_of "$host" "$dir")'"
  rsync -a "$script" "$(at "$host" "$work/play.input")"
  on "$host" "cd '$work'; CYBERLANE_OFFSCREEN=1 CYBERLANE_UI_SCALE=2 CYBERLANE_LAN_PORT=$PORT XDG_STATE_HOME='$work/state' XDG_DATA_HOME='$work/data' \
    nohup '$dir/cyberlane' -CyberlaneInput='$work/play.input' -CyberlaneShot='$work/play.png' -CyberlaneLogIntents -nosound -unattended -nosplash $extra \
    >'$work/start.log' 2>&1 </dev/null & echo \$!"
}
log_of() { echo "$2/Game/Cyberlane/Saved/Logs/Cyberlane.log"; }
# said <ssh> <delivery> <text> <seconds>: waits until the game's log holds the text.
said() {
  local host=$1 dir=$2 text=$3 limit=$4 i
  for i in $(seq 1 "$limit"); do on "$host" "grep -a -q '$text' '$(log_of "$host" "$dir")' 2>/dev/null" && return 0; sleep 1; done
  return 1
}
# ended <ssh> <pid> <seconds>: waits for the launcher's end; ends it (and with it its game and servers) after the limit.
ended() {
  local host=$1 pid=$2 limit=$3 i
  for i in $(seq 1 "$limit"); do on "$host" "kill -0 $pid 2>/dev/null" || return 0; sleep 2; done
  echo "run: the launcher $pid on $host did not end in time; ending it"
  # The launcher and everything that descends from it, by their pids (where the game does not run in an FHS
  # environment the launcher's own end leaves the game's program running, and with it the server it hosts).
  on "$host" "family() { local c; echo \$1; for c in \$(ps -o pid= --ppid \$1); do family \$c; done; }
    all=\$(family $pid); kill -TERM \$all 2>/dev/null; sleep 8; kill -KILL \$all 2>/dev/null; true"
  return 1
}
# fetch <ssh> <delivery> <side> <out>: logs and stills (as JPEG) of one side.
fetch() {
  local host=$1 dir=$2 side=$3 out=$4/$3 work="$2.lan-check/$3" f
  mkdir -p "$out"
  rsync -a "$(at "$host" "$(log_of "$host" "$dir")")" "$out/game.log" 2>/dev/null || true
  for f in launcher.log server.log lan-server.log; do rsync -a "$(at "$host" "$work/state/cyberlane/$f")" "$out/" 2>/dev/null || true; done; true 2>/dev/null || true
  rsync -a "$(at "$host" "$work/")" --include 'play-*.png' --exclude '*' "$out/" 2>/dev/null || true
  for f in "$out"/play-*.png; do
    [ -f "$f" ] || continue
    python3 -c "import sys; from PIL import Image; Image.open(sys.argv[1]).convert('RGB').save(sys.argv[2], quality=88)" "$f" "${f%.png}.jpg" && rm -f "$f"
  done
}
digest() {
  echo "--- $1"
  grep -a -E "CYBERLANE (client|screen|script|intent (Lan[HJL]|Room|Quick|MoveTo))|Fatal|VkResult" "$2/$1/game.log" | grep -a -v "still /\|own Integrity\|toast\|structures\|slots:\|field's\|units:" \
    | sed 's/^\[[^]]*\]\[[ 0-9]*\]//; s/Log[A-Za-z]*: Display: //' | cut -c1-220
}

case "$MODE" in
  match|list)
    HOST=$1; HDIR=$2; GUEST=$3; GDIR=$4; OUT=$5
    mkdir -p "$OUT"; TMP=$(mktemp -d)
    hs=host.input; gs=${CYBERLANE_LAN_GUEST_SCRIPT:-guest.input}; [ "$MODE" = list ] && { hs=list-host.input; gs=list.input; }
    hpid=$(start "$HOST" "$HDIR" host "$HERE/$hs")
    echo "run: host launcher $hpid on $HOST"
    said "$HOST" "$HDIR" "CYBERLANE script: lan hosting" 180 || echo "run: the host is not hosting after 180 s"
    ADDRESS=$(on "$HOST" "grep -a 'CYBERLANE script: lan hosting' '$(log_of "$HOST" "$HDIR")' | sed -n 's/.*address \"\([0-9.:]*\)\".*/\1/p' | head -1")
    NAME=$(on "$HOST" "sed -n 's/.*\"cyberlane.name\": *\"\([^\"]*\)\".*/\1/p' '$HDIR.lan-check/host/data/cyberlane/User/client.json' 2>/dev/null | head -1")
    echo "run: the host's address is $ADDRESS"
    sed "s/@ADDRESS@/$ADDRESS/; s/@FIELD@/$FIELD/; s/@WALK@/${CYBERLANE_LAN_WALK:-7 84}/; s/@GAME@/${CYBERLANE_LAN_GAME:-Join ${NAME:-Player} · 4 vs 4 · District · 1\/8 players}/" "$HERE/$gs" >"$TMP/guest.input"
    gpid=$(start "$GUEST" "$GDIR" guest "$TMP/guest.input" "${CYBERLANE_LAN_GUEST_ARGS:-}")
    echo "run: guest launcher $gpid on $GUEST"
    ended "$HOST" "$hpid" $((LIMIT / 2)); hrc=$?
    ended "$GUEST" "$gpid" 60; grc=$?
    fetch "$HOST" "$HDIR" host "$OUT"; fetch "$GUEST" "$GDIR" guest "$OUT"
    digest host "$OUT"; digest guest "$OUT"
    echo "--- the host's server"; cat "$OUT/host/lan-server.log" 2>/dev/null
    rm -rf "$TMP"
    [ "$hrc" = 0 ] && [ "$grc" = 0 ] ;;
  blind)
    # run.sh blind <host ssh> <host delivery> <guest ssh> <guest program> <content dir on the guest> <out dir>
    # The guest is a machine that cannot draw the game: native/tests/live/lanGuest.test.cpp (t.live.lanGuest), the
    # client's logic alone. It hears the host's game in the network, joins it from the list, and its output is its proof.
    HOST=$1; HDIR=$2; GUEST=$3; PROGRAM=$4; CONTENT=$5; OUT=$6
    mkdir -p "$OUT/guest"
    hpid=$(start "$HOST" "$HDIR" host "$HERE/list-host.input")
    echo "run: host launcher $hpid on $HOST"
    on "$GUEST" "CL_CONTENT='$CONTENT' CL_LAN_GUEST=$PORT timeout 300 '$PROGRAM'" >"$OUT/guest/guest.log" 2>&1; grc=$?
    ended "$HOST" "$hpid" 60; hrc=$?
    fetch "$HOST" "$HDIR" host "$OUT"; digest host "$OUT"
    echo "--- guest ($GUEST, exit $grc)"; cat "$OUT/guest/guest.log"
    echo "--- the host's server"; cat "$OUT/host/lan-server.log" 2>/dev/null
    [ "$hrc" = 0 ] && [ "$grc" = 0 ] ;;
  errors)
    HOST=$1; HDIR=$2; SILENT=$3; OUT=$4
    mkdir -p "$OUT"; TMP=$(mktemp -d)
    # The game's own server takes the first free port from 8787 (the launcher); a port nothing listens on is its neighbour.
    OWN=$(on "$HOST" "p=8787; while ss -Hltn \"sport = :\$p\" 2>/dev/null | grep -q .; do p=\$((p + 1)); done; echo \$p")
    UNUSED=$(on "$HOST" "p=$((PORT + 9)); while ss -Hltn \"sport = :\$p\" 2>/dev/null | grep -q .; do p=\$((p + 1)); done; echo \$p")
    sed "s/@FIELD@/$FIELD/; s/@UNUSED@/$UNUSED/; s/@OWN@/$OWN/; s/@SILENT@/$SILENT/" "$HERE/errors.input" >"$TMP/errors.input"
    pid=$(start "$HOST" "$HDIR" errors "$TMP/errors.input")
    echo "run: launcher $pid on $HOST (own server on $OWN, nothing on $UNUSED, silent $SILENT)"
    ended "$HOST" "$pid" $((LIMIT / 2)); rc=$?
    fetch "$HOST" "$HDIR" errors "$OUT"; digest errors "$OUT"
    rm -rf "$TMP"
    [ "$rc" = 0 ] ;;
  *) sed -n 2,17p "$0"; exit 2 ;;
esac
