// The game's own path against a live server: cl::view::Client::create with a server's address, typed intents in,
// typed frames out, exactly the calls the engine makes. The address comes from the environment
// (CL_LIVE_SERVER=ws://127.0.0.1:8787/ws); without it the test says so and passes. port/client/live.sh runs it.
//
// What a drawing side must send for a match against bots, and nothing more: QuickPlay on the home screen, and on the
// loading screen LoadingProgress with `ready` once it can draw (without it the server waits a minute for this seat).
#include <chrono>
#include <cstdlib>
#include <thread>

#include "base/test.h"
#include "client/view/client.h"

namespace cl::client {

CL_TEST("live door: Client::create, QuickPlay, LoadingProgress and orders against the server named by CL_LIVE_SERVER") {
  const char* url = std::getenv("CL_LIVE_SERVER");  // NOLINT(concurrency-mt-unsafe): read once, nothing sets it
  if (url == nullptr || std::string(url).empty()) {
    test::ok(true, "CL_LIVE_SERVER is not set: no server to play against (port/client/live.sh sets it)");
    return;
  }
  view::ClientConfig config;
  config.contentDir = base::repoPath("content");
  config.userDir = base::repoPath("native/tests/client/tapes");
  config.serverUrl = url;
  const auto created = std::chrono::steady_clock::now();
  const std::unique_ptr<view::Client> client = view::Client::create(config);
  const double createMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - created).count();
  test::ok(createMs < test::timeLimit(250), base::cat("Client::create does not wait for the network (", createMs, " ms)"));

  double home = 0;
  double loading = 0;
  double match = 0;
  double withSelf = 0;
  double moved = 0;
  double slowest = 0;
  view::Vec2 start;
  bool asked = false;
  auto last = std::chrono::steady_clock::now();
  for (double i = 0; i < 60 * 40 && match < 60 * 15; i++) {
    std::this_thread::sleep_for(std::chrono::microseconds(16667));
    const auto at = std::chrono::steady_clock::now();
    const double seconds = std::chrono::duration<double>(at - last).count();
    last = at;
    const view::Frame& frame = client->advance(seconds);
    slowest = base::max(slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - at).count());
    if (frame.screen == view::Screen::Home) {
      home++;
      if (home == 5 && !asked) {
        asked = true;
        client->send(view::Intent(view::QuickPlay{}));
      }
    }
    if (frame.screen == view::Screen::Loading) {
      loading++;
      view::LoadingProgress progress;
      progress.modelsDone = 40;
      progress.modelsTotal = 40;
      progress.soundsDone = 40;
      progress.soundsTotal = 40;
      progress.built = 1.f;
      progress.warm = 1.f;
      progress.settled = true;
      progress.ready = loading > 20;
      client->send(view::Intent(progress));
    }
    if (frame.screen != view::Screen::Match) continue;
    match++;
    const view::Entity* self = frame.find(frame.self.entity);
    if (self != nullptr) {
      if (withSelf == 0) start = self->pos;
      withSelf++;
      moved = base::max(moved, static_cast<double>(std::hypot(self->pos.x - start.x, self->pos.y - start.y)));
    }
    if (base::mod(match, 45) == 1) {
      view::AttackMoveTo order;
      order.pos = view::Vec2{frame.map.width / 2, frame.map.height / 2};
      client->send(view::Intent(view::AttackMoveMode{}));
      client->send(view::Intent(order));
    }
  }
  test::ok(loading > 0, base::cat("the match loaded (", loading, " frames of the loading screen)"));
  test::ok(match >= 60 * 15, base::cat("fifteen seconds of the match were played (", match, " frames)"));
  test::ok(withSelf > 60 * 8, base::cat("the own Operative is in the typed frame (", withSelf, " frames)"));
  test::ok(moved > 4, base::cat("it walked where the typed order sent it (", moved, " m)"));
  test::ok(slowest < test::timeLimit(100), base::cat("no advance() held the game thread (the slowest took ", slowest, " ms)"));
}

}  // namespace cl::client
