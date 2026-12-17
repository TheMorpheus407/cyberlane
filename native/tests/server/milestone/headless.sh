#!/usr/bin/env bash
# Starts a cyberlane_server and plays the TypeScript reference client on it (headless.mjs).
# Run on the build machine, from a checkout that has its node_modules:
#   bash native/tests/server/milestone/headless.sh <cyberlane_server> <content dir> [seconds]
export PATH=$HOME/.local/opt/node/bin:$PATH
HERE=$(cd "$(dirname "$0")" && pwd)
BIN=$1; CONTENT=$2; SECONDS_=${3:-40}
PORT=$((30000 + RANDOM % 20000))
CL_CONTENT="$CONTENT" "$BIN" --port $PORT --no-log > /tmp/cl-headless-server.$$ 2>&1 &
PID=$!
sleep 1
# ws is found from this file's place; the client's own modules from the current directory.
node --import ./port/client/lib/register.mjs "$HERE/headless.mjs" ws://127.0.0.1:$PORT/ws "$SECONDS_" 2>&1 | grep -v -e ExperimentalWarning -e trace-warnings
RC=${PIPESTATUS[0]}
kill -TERM $PID; wait $PID; echo "  cyberlane_server said: $(tr '\n' ';' < /tmp/cl-headless-server.$$ | cut -c1-300) and ended with $?"
rm -f /tmp/cl-headless-server.$$
exit $RC
