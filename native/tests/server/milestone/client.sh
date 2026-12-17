#!/usr/bin/env bash
# The C++ client on a seat of cyberlane_server. Its live test (native/tests/client/seamLive.test.cpp,
# built by port/client/live.sh into /tmp/cl-live-test on the build machine) asks for a quick
# match, which is the server's first mode: 4v4 on District, the client on one seat, native/bots on the seven others,
# through the loading screen and the common start, twenty seconds in real time. Then the server's command log of that
# match is played again by the TypeScript simulation (packages/league/src/cli/replay.ts): every window's state hash
# and the end must be the ones cyberlane_server wrote.
# Run on the build machine, from a checkout that has its node_modules:
#   native/tests/server/milestone/client.sh <cyberlane_server> <client test program> [seed] [content dir of the client]
set -uo pipefail
export PATH=$HOME/.local/opt/node/bin:$PATH
BIN=$1; CLIENT=$2; SEED=${3:-7}; CLIENT_CONTENT=${4:-$PWD/content}
PORT=$((30000 + RANDOM % 20000))
LOGS=$(mktemp -d)
CL_CONTENT="$PWD/content" "$BIN" --port $PORT --host 127.0.0.1 --log-dir "$LOGS" --seed "$SEED" > "$LOGS/server.out" 2>&1 &
PID=$!
for _ in $(seq 1 40); do grep -q "ws://" "$LOGS/server.out" 2>/dev/null && break; sleep 0.25; done
CL_CONTENT="$CLIENT_CONTENT" CL_LIVE_SERVER="ws://127.0.0.1:$PORT/ws" timeout 120 "$CLIENT" > "$LOGS/client.out" 2>&1
RC=$?
sed 's/^/  client: /' "$LOGS/client.out" | tail -14
kill -TERM $PID; wait $PID; SERVER_RC=$?
echo "  cyberlane_server said: $(tr '\n' ';' < "$LOGS/server.out" | cut -c1-500)"
echo "  and ended with $SERVER_RC"
LOG=$(ls "$LOGS"/*.log.jsonl 2>/dev/null | head -1)
if [ -z "$LOG" ]; then echo "client: no command log"; exit 1; fi
python3 -c '
import json, sys, collections
lines = [json.loads(l) for l in open(sys.argv[1]) if l.strip()]
per = collections.Counter(c[0] for l in lines for c in l.get("c", []))
h, e = lines[0], lines[-1]
print("  the log:", h["mode"], "on", h["map"], "seed", h["seed"], len(lines) - 2, "windows, commands per seat", dict(sorted(per.items())), "end", e)
' "$LOG"
node packages/league/src/cli/replay.ts "$LOG" 2>&1 | grep -v -e ExperimentalWarning -e trace-warnings | sed 's/^/  replay: /'
REPLAY=${PIPESTATUS[0]}
mkdir -p tmp/remote-out && cp "$LOG" tmp/remote-out/client-match.log.jsonl
rm -rf "$LOGS"
if [ $RC -eq 0 ] && [ $SERVER_RC -eq 0 ] && [ "$REPLAY" -eq 0 ]; then echo "client: the C++ client played on cyberlane_server; the TypeScript replay has every hash"; exit 0; fi
echo "client: FAILED (client $RC, server $SERVER_RC, replay $REPLAY)"; exit 1
