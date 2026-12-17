#!/usr/bin/env bash
# The C++ client live against the TypeScript match server, on the build machine: builds the test
# native/tests/client/seamLive.test.cpp there (port/check.sh), starts the server of a checkout that has its node
# modules on a local port, and lets the client play a quick match against bots over ws://.
#   usage: bash port/client/live.sh [checkout on the build machine] [port]
#   default checkout: <build root>/cyberlane-run/port-host-next (a tree whose server speaks this client's protocol)
set -euo pipefail
cd "$(dirname "$0")/../.."
REMOTE=${CL_CHECK_REMOTE:-${CYBERLANE_BUILD_HOST:?set CYBERLANE_BUILD_HOST (see unreal/Cyberlane/Build/machines.env.example)}}
CHECKOUT=${1:-${CYBERLANE_BUILD_ROOT:-cyberlane-build}/cyberlane-run/port-host-next}
PORT=${2:-18797}
# The copy port/check.sh keeps of this checkout on the build machine (its content/ is what the client reads).
KEY=$(printf '%s:%s' "$(hostname)" "$(pwd)" | sha1sum | cut -c1-12)
# Two tests: the logic through the seam's socket (seamLive), and the game's own path through Client::create (seamLiveDoor).
TESTS=${CL_LIVE_TESTS:-seamLive seamLiveDoor}
for t in $TESTS; do
  out=$(CL_CHECK_KEEP=/tmp/cl-live-$t CL_CHECK_TIDY=0 CL_CHECK_REMOTE=$REMOTE bash port/check.sh native/tests/client/$t.test.cpp 2>&1) || { echo "$out" | tail -20; exit 1; }
done
ssh "$REMOTE" "bash -s" <<REMOTE_SCRIPT
content=~/${CYBERLANE_BUILD_ROOT:-cyberlane-build}/cyberlane-check/$KEY/content
cd ~/$CHECKOUT || exit 1
node packages/server/src/main.ts --port $PORT --host 127.0.0.1 --no-log > /tmp/cl-live-server.log 2>&1 &
server=\$!
for i in 1 2 3 4 5 6 7 8 9 10; do grep -q . /tmp/cl-live-server.log 2>/dev/null && break; sleep 0.5; done
code=0
for t in $TESTS; do
  CL_CONTENT=\$content CL_LIVE_SERVER=ws://127.0.0.1:$PORT/ws timeout 120 /tmp/cl-live-\$t > /tmp/cl-live-test.log 2>&1 || code=1
  tail -15 /tmp/cl-live-test.log
done
echo "client tests: exit \$code"
kill \$server 2>/dev/null
echo "server said: \$(head -3 /tmp/cl-live-server.log | cut -c1-200)"
exit \$code
REMOTE_SCRIPT
