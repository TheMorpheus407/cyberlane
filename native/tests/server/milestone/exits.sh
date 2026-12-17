#!/usr/bin/env bash
# A cyberlane_server ended with SIGTERM in four states (idle, a guest, a room, a running match): what it prints and
# the exit code of each.   usage: native/tests/server/milestone/exits.sh <cyberlane_server>
export PATH=$HOME/.local/opt/node/bin:$PATH
BIN=$1
HELLO='{"t":"hello","v":9,"name":"T"}'; CREATE='{"t":"create","mode":"1v1","map":"backstreet"}'
run() {  # run <label> <seconds> <frames...>
  local label=$1 seconds=$2; shift 2
  local port=$((30000 + RANDOM % 20000))
  CL_CONTENT="$PWD/content" "$BIN" --port $port --no-log --speed 40 > /tmp/cl-exits.$$ 2>&1 &
  local pid=$!
  sleep 1
  [ $# -gt 0 ] && node native/tests/server/milestone/talk.mjs ws://127.0.0.1:$port/ws "$seconds" "$@" > /dev/null 2>&1
  kill -TERM $pid; wait $pid; local rc=$?
  echo "$label: exit $rc; $(grep -v -e 'Cyberlane match server' -e '^room ' /tmp/cl-exits.$$ | tr '\n' ' ' | cut -c1-200)"
  rm -f /tmp/cl-exits.$$
}
run idle 0
run "a guest" 1 "$HELLO"
run "a room" 1 "$HELLO" "$CREATE"
run "a running match" 3 "$HELLO" "$CREATE" '{"t":"start"}' '{"t":"ready"}'
run "a match that ended" 14 "$HELLO" "$CREATE" '{"t":"start"}' '{"t":"ready"}'
