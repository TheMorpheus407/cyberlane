// The game's native path on Windows, compiled the way UnrealBuildTool compiles the game's modules there (MSVC, /MD,
// C++ exceptions off, _HAS_EXCEPTIONS=0) and linked with native/'s libraries as Clang built them for the game
// (Build/ship/windows/build.ps1, step native). It makes the calls CyberlaneGame makes (cl::view::Client::create,
// advance, send; Private/Client/ClientSubsystem.cpp) and plays a quick match against bots on a live server, as
// native/tests/client/seamLiveDoor.test.cpp does. What it proves without the engine: the two compilers agree on every
// type of the seam, the libraries link into an MSVC program, and the client plays over the network on Windows.
//
//   seam_check.exe <content dir> <user dir> ws://<host>:<port>/ws [seconds of match]
//
// Prints what it saw and the advance() times; exit 0 if the match loaded, was played and the own Operative walked.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include "client/view/client.h"

int main(int argc, char** argv) {
  if (argc < 4) {
    std::fprintf(stderr, "usage: seam_check <content dir> <user dir> <ws url> [seconds]\n");
    return 2;
  }
  cl::view::ClientConfig config;
  config.contentDir = argv[1];
  config.userDir = argv[2];
  config.serverUrl = argv[3];
  const double matchSeconds = argc > 4 ? std::atof(argv[4]) : 30.0;
  const auto created = std::chrono::steady_clock::now();
  std::unique_ptr<cl::view::Client> client = cl::view::Client::create(config);
  const double createMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - created).count();

  int home = 0, loading = 0, match = 0, withSelf = 0, entitiesMost = 0;
  double moved = 0, slowest = 0, sum = 0;
  int samples = 0;
  cl::view::Vec2 start{};
  bool asked = false;
  std::vector<double> times;
  const auto begun = std::chrono::steady_clock::now();
  auto last = begun;
  double loadingAt = -1, matchAt = -1;
  for (int i = 0; i < 60 * 300 && match < 60 * matchSeconds; i++) {
    std::this_thread::sleep_for(std::chrono::microseconds(16667));
    const auto at = std::chrono::steady_clock::now();
    const double seconds = std::chrono::duration<double>(at - last).count();
    last = at;
    const cl::view::Frame& frame = client->advance(seconds);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - at).count();
    slowest = std::max(slowest, ms);
    sum += ms;
    samples++;
    times.push_back(ms);
    const double since = std::chrono::duration<double>(at - begun).count();
    if (frame.screen == cl::view::Screen::Home) {
      home++;
      if (home == 5 && !asked) {
        asked = true;
        client->send(cl::view::Intent(cl::view::QuickPlay{}));
        std::printf("%6.2f s  home: QuickPlay\n", since);
      }
    }
    if (frame.screen == cl::view::Screen::Loading) {
      if (loading == 0) {
        loadingAt = since;
        std::printf("%6.2f s  loading\n", since);
      }
      loading++;
      cl::view::LoadingProgress progress;
      progress.modelsDone = progress.modelsTotal = 40;
      progress.soundsDone = progress.soundsTotal = 40;
      progress.built = 1.f;
      progress.warm = 1.f;
      progress.settled = true;
      progress.ready = loading > 20;
      client->send(cl::view::Intent(progress));
    }
    if (frame.screen != cl::view::Screen::Match) continue;
    if (match == 0) {
      matchAt = since;
      std::printf("%6.2f s  match (map %.0f x %.0f m)\n", since, frame.map.width, frame.map.height);
    }
    match++;
    entitiesMost = std::max(entitiesMost, static_cast<int>(frame.entities.size()));
    const cl::view::Entity* self = frame.find(frame.self.entity);
    if (self != nullptr) {
      if (withSelf == 0) start = self->pos;
      withSelf++;
      moved = std::max(moved, static_cast<double>(std::hypot(self->pos.x - start.x, self->pos.y - start.y)));
      if (match % 300 == 1) std::printf("%6.2f s  own Operative at %.2f/%.2f, %d entities in the frame\n", since, self->pos.x, self->pos.y, static_cast<int>(frame.entities.size()));
    }
    if (match % 45 == 1) {
      cl::view::AttackMoveTo order;
      order.pos = cl::view::Vec2{frame.map.width / 2, frame.map.height / 2};
      client->send(cl::view::Intent(cl::view::AttackMoveMode{}));
      client->send(cl::view::Intent(order));
    }
  }
  std::sort(times.begin(), times.end());
  const auto pct = [&](double p) { return times.empty() ? 0.0 : times[std::min(times.size() - 1, static_cast<size_t>(p * static_cast<double>(times.size())))]; };
  std::printf("Client::create %.1f ms; frames: home %d, loading %d (from %.1f s), match %d (from %.1f s), own Operative in %d, most entities %d\n", createMs, home, loading,
              loadingAt, match, matchAt, withSelf, entitiesMost);
  std::printf("advance(): mean %.3f ms, median %.3f, p99 %.3f, max %.3f over %d frames\n", samples ? sum / samples : 0.0, pct(0.5), pct(0.99), slowest, samples);
  std::printf("the own Operative walked %.1f m from its start\n", moved);
  const bool ok = loading > 0 && match >= 60 * matchSeconds && withSelf > 60 * matchSeconds / 2 && moved > 4 && createMs < 250;
  std::printf("SEAM CHECK %s\n", ok ? "OK" : "FAILED");
  return ok ? 0 : 1;
}
