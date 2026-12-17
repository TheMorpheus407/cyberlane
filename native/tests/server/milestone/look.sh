#!/usr/bin/env bash
# Starts a cyberlane_server for a few seconds and says frames to it (talk.mjs); prints both sides. For looking by hand.
# usage: native/tests/server/milestone/look.sh <cyberlane_server> <seconds> '<json>'...
export PATH=$HOME/.local/opt/node/bin:$PATH
BIN=$1; SECONDS_=$2; shift 2
PORT=$((30000 + RANDOM % 20000))
CL_CONTENT="$PWD/content" timeout $((SECONDS_ + 3)) "$BIN" --port $PORT --no-log --speed 40 2>&1 | sed 's/^/server: /' | cut -c1-700 &
sleep 1
node native/tests/server/milestone/talk.mjs ws://127.0.0.1:$PORT/ws "$SECONDS_" "$@" 2>&1 | cut -c1-300
wait
