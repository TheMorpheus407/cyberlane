// The client against a match server that runs somewhere else: the TypeScript server, or the native one started by
// hand. The address comes from the environment (CL_LIVE_SERVER=ws://127.0.0.1:8787/ws); without it there is nothing
// to connect to and the test says so and passes. port/client/live.sh starts a server and runs this test against it.
#include <cstdlib>

#include "base/test.h"
#include "tests/client/seamLivePlay.h"

namespace cl::client {

CL_TEST("live: a quick match against bots on the server named by CL_LIVE_SERVER") {
  const char* url = std::getenv("CL_LIVE_SERVER");  // NOLINT(concurrency-mt-unsafe): read once, nothing sets it
  if (url == nullptr || std::string(url).empty()) {
    test::ok(true, "CL_LIVE_SERVER is not set: no server to play against (port/client/live.sh sets it)");
    return;
  }
  playQuickMatch(url);
}

}  // namespace cl::client
