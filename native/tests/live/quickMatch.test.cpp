// The client against the match server, both of native/, over a real socket: what the game does when it is
// started with a server's ws:// address. The server runs in this process on a free local port with its bots; the
// client connects through the seam's socket and plays a quick match (tests/client/seamLivePlay.cpp).
#include "base/test.h"
#include "net/loop.h"
#include "server/server.h"
#include "tests/client/seamLivePlay.h"

namespace cl::client {

CL_TEST("live: a quick match against bots on the native server over ws://") {
  const auto options = base::make<server::ServerOptions>({});
  options->port = 0;
  options->seed = 7;
  options->logDir = base::Opt<base::Null<std::string>>(base::Null<std::string>(base::none));
  options->loading = base::make<server::LoadingTimesPatch>({.countdownMs = 1000});
  options->log = base::Fn<void(std::string)>([](std::string /*line*/) {});
  const auto server = server::startServer(options);
  test::ok(base::startsWith(server->wsUrl, "ws://"), base::cat("the server listens at ", server->wsUrl));
  playQuickMatch(server->wsUrl);
  server->close();
  net::runFor(50);
}

}  // namespace cl::client
