// The shown clock and the delay (client/game/timeline) over lines of different kinds, next to a clock that follows
// every arrival at once and always draws 1.5 windows in the past, as the client did before.
#include "client/game/timeline.h"

#include "base/inexact.h"
#include "base/test.h"
#include "league/content.h"
#include "sim/context.h"
#include "sim/view/types.h"
#include "sim/view/view.h"
#include "sim/world/world.h"

namespace cl::client {

namespace {

constexpr double RATE = 30;
constexpr double FRAME = 1000.0 / 60;
/** What the picture bridges when a view is late (lateViews.cpp). */
constexpr double BRIDGED = 3;

struct Line {
  std::string name;
  double window = 3;
  double latency = 12.5;
  double jitter = 0.3;
  /** Share of the packets that are lost; the view waits for the second try and holds up those behind it. */
  double loss = 0;
  /** Nothing comes through for 100 to 200 ms every 2 to 6 s. */
  bool stalls = false;
};

struct Arrival {
  double tick;
  double ms;
};

/** mulberry32: the same line in every run. */
class Dice {
 public:
  double roll() {
    state += 0x6D2B79F5;
    std::uint32_t t = (state ^ (state >> 15)) * (1 | state);
    t = (t + (t ^ (t >> 7)) * (61 | t)) ^ t;
    return (t ^ (t >> 14)) / 4294967296.0;
  }

 private:
  std::uint32_t state = 7;
};

base::Array<Arrival> arrivals(const Line& line, double count) {
  Dice dice;
  const base::Array<Arrival> out;
  const double step = line.window * 1000 / RATE;
  double last = 0;
  double stallAt = 3000;
  double stallEnd = stallAt + 150;
  for (double k = 1; k <= count; k++) {
    const double sent = k * step;
    double at = sent + line.latency - base::inexact::log(1 - dice.roll()) * line.jitter;
    if (dice.roll() < line.loss) at += base::min(step + 2.5 * line.latency, 4 * line.latency + 50);
    if (line.stalls && sent >= stallAt) {
      if (sent < stallEnd) {
        at = base::max(at, stallEnd + line.latency);
      } else {
        stallAt = stallEnd + 2000 + dice.roll() * 4000;
        stallEnd = stallAt + 100 + dice.roll() * 100;
      }
    }
    last = base::max(last, at);
    out.push({k * line.window, last});
  }
  return out;
}

/** The clock before: every better arrival moves it at once. */
struct OldClock {
  double window;
  base::Null<double> offset = base::none;
  double last = 0;

  void push(double tick, double ms) {
    const double sample = tick - ms * RATE / 1000;
    if (offset == base::none || sample > *offset || sample < *offset - 3 * window)
      offset = sample;
    else
      offset = base::max(sample, *offset - 0.5 * (ms - last) / 1000);
    last = ms;
  }
  double now(double ms) const { return ms * RATE / 1000 + *offset; }
};

base::Ref<sim::PlayerView> viewAt(double tick) {
  static const auto view = [] {
    const auto content = league::loadContent("backstreet", "1v1");
    const auto ctx = sim::createContext(content->map, content->balance, content->mode);
    return sim::buildPlayerView(ctx, sim::createWorld(ctx, 1), 0);
  }();
  const auto copy = base::make<sim::PlayerView>(*view);
  copy->tick = tick;
  return copy;
}

struct Seen {
  double frames = 0;
  double now = 0;
  double delay = 0;
  /** Frames further past the newest view than is bridged. */
  double stood = 0;
  double slowest = base::Infinity;
  double fastest = 0;
  double render = base::NaN;

  void frame(double clock, double drawn, double newest, double bridged) {
    frames++;
    now += clock;
    delay += clock - drawn;
    if (drawn > newest + bridged + 1e-9) stood++;
    if (!base::isNaN(render)) {
      slowest = base::min(slowest, (drawn - render) / (FRAME * RATE / 1000));
      fastest = base::max(fastest, (drawn - render) / (FRAME * RATE / 1000));
    }
    render = drawn;
  }
};

struct Both {
  Seen before;
  Seen after;
};

Both watch(const Line& line) {
  const auto arr = arrivals(line, 1800);
  const auto timeline = base::create<Timeline>(RATE, line.window);
  OldClock old{line.window};
  Both seen;
  double i = 0;
  double newest = 0;
  for (double ms = arr[0].ms; ms < arr[arr.length() - 1].ms; ms += FRAME) {
    for (; i < arr.length() && arr[i].ms <= ms; i++) {
      newest = arr[i].tick;
      timeline->push(viewAt(newest), ms);
      test::ok(timeline->now(ms) >= newest - 1e-9, "the clock is never behind a view that is here");
      old.push(newest, ms);
    }
    if (ms < 8000) {
      timeline->now(ms);
      continue;
    }
    seen.before.frame(old.now(ms), old.now(ms) - 1.5 * line.window, newest, 0);
    seen.after.frame(timeline->now(ms), timeline->renderTick(ms), newest, BRIDGED);
  }
  return seen;
}

}  // namespace

CL_TESTS() {
  const base::Array<Line> lines = {
      {.name = "5 ms", .latency = 2.5},
      {.name = "25 ms"},
      {.name = "50 ms with 1 % loss", .latency = 25, .loss = 0.02},
      {.name = "100 ms with 1 % loss", .latency = 50, .loss = 0.02},
      {.name = "50 ms with 15 ms jitter", .latency = 25, .jitter = 15},
      {.name = "a wireless line with stalls", .latency = 5, .stalls = true},
      {.name = "a window of 8 ticks, 50 ms with 1 % loss", .window = 8, .latency = 25, .loss = 0.02},
  };
  for (const auto& line : lines) {
    test::add(base::cat("clock over ", line.name, ": even, no later and never standing longer than before"), [=] {
      const auto seen = watch(line);
      const auto& a = seen.after;
      const auto& b = seen.before;
      test::ok(a.slowest > 0.95 && a.fastest < 1.15, base::cat("the pace stays between ", a.slowest, " and ", a.fastest));
      test::ok(a.now / a.frames >= b.now / b.frames - 1e-3,
               base::cat("the own Operative's clock is no later: ", (a.now - b.now) / a.frames, " ticks"));
      test::ok(a.now - a.delay >= b.now - b.delay, "the others are drawn no later");
      test::ok(a.stood <= b.stood, base::cat("the picture stands in ", a.stood, " frames, before in ", b.stood));
    });
  }
}

CL_TEST("clock: over a good line the others are drawn closer to now than over one with late views") {
  const auto good = watch({.name = "good"}).after;
  const auto bad = watch({.name = "bad", .latency = 25, .loss = 0.02}).after;
  test::ok(good.delay / good.frames < 3.9, base::cat("good line: ", good.delay / good.frames, " ticks"));
  test::ok(bad.delay / bad.frames > 4.3, base::cat("line with loss: ", bad.delay / bad.frames, " ticks"));
}

CL_TEST("clock: when the server's clock is somewhere else, both the own and the drawn time are there at once") {
  const auto timeline = base::create<Timeline>(RATE, 3);
  for (double k = 0; k < 40; k++) {
    timeline->push(viewAt(k * 3), k * 100);
    timeline->now(k * 100);
  }
  timeline->push(viewAt(600), 4000);
  test::equal(timeline->now(4000), 600);
  test::ok(timeline->delay(4000) <= 4.5, base::cat("delay ", timeline->delay(4000)));
}

CL_TEST("clock: a way that becomes longer for good is followed after a second") {
  const auto timeline = base::create<Timeline>(RATE, 3);
  double arrived = 0;
  const auto run = [&](double untilMs, double latency) {
    for (; arrived * 100 + latency < untilMs; arrived++) timeline->push(viewAt(arrived * 3), arrived * 100 + latency);
  };
  run(5000, 20);
  const double before = timeline->now(5000);
  run(8000, 400);
  const double after = timeline->now(8000);
  test::ok(before > 149 && before < 150.1, base::cat("first ", before));
  test::ok(after < 240 - 11, base::cat("then ", after));
}

namespace {

/** A game whose frames take `frame` ms each and that tells the client of 100 ms a frame at most, on a line of 20 ms. */
struct Game {
  double window;
  base::Ref<Timeline> timeline = base::create<Timeline>(RATE, window);
  double real = 0;
  double told = 0;
  double sent = 0;
  double tick = 0;
  /** How far the clock is from the server's tick, and the longest delay so far. */
  double off = 0;
  double longest = 0;

  explicit Game(double window) : window(window) {}

  void run(double ms, double frame = FRAME) {
    for (const double end = real + ms; real < end;) {
      real += frame;
      told += base::min(frame, 100);
      for (; sent + 20 <= real; sent += window * 1000 / RATE) timeline->push(viewAt(tick += window), told);
      // Each view is sent when its tick begins.
      off = timeline->now(told) - (tick + (real - 20 - (sent - window * 1000 / RATE)) * RATE / 1000);
      longest = base::max(longest, timeline->delay(told));
    }
  }

  /** The server does nothing for `ms` and then goes on where it was. */
  void serverStands(double ms) { sent += ms; }
};

}  // namespace

CL_TEST("clock: slow frames and a program that stood still do not leave the others drawn far in the past") {
  for (const double window : {3.0, 8.0}) {
    const auto back = [&](const std::string& what, base::Fn<void(Game&)> upset) {
      Game g(window);
      g.run(10000);
      g.longest = 0;
      upset(g);
      g.run(FRAME);
      test::ok(g.longest <= 1.5 * window + 1 + 1e-9, base::cat(what, ", window ", window, ": the delay went up to ", g.longest, " ticks"));
      g.run(1500);
      const double delay = g.timeline->delay(g.told);
      test::ok(delay <= 1.5 * window + 1e-9, base::cat(what, ", window ", window, ": ", delay, " ticks after 1.5 s"));
      test::ok(base::abs(g.off) < 1, base::cat(what, ", window ", window, ": the clock is off by ", g.off, " ticks"));
    };
    back("40 frames of 150 ms", [](Game& g) { g.run(6000, 150); });
    back("30 s at 8 frames a second", [](Game& g) { g.run(30000, 125); });
    back("a hitch of 190 ms every 2 s", [](Game& g) {
      for (double i = 0; i < 20; i++) {
        g.run(190, 190);
        g.run(2000);
      }
    });
    for (const double stood : {1000.0, 4000.0, 15000.0}) back(base::cat("a stop of ", stood, " ms"), [=](Game& g) { g.run(stood, stood); });
    back("30 frames a second", [](Game& g) { g.run(5000, 1000.0 / 30); });
    back("15 frames a second", [](Game& g) { g.run(5000, 1000.0 / 15); });
  }
}

CL_TEST("clock: after a server that stood still it is right with the third view") {
  for (const double window : {3.0, 8.0}) {
    Game g(window);
    g.run(10000);
    g.serverStands(2000);
    g.run(2000 + 3 * window * 1000 / RATE);
    test::ok(base::abs(g.off) < 1, base::cat("window ", window, ": off by ", g.off, " ticks"));
    test::ok(g.timeline->delay(g.told) <= 1.5 * window + 1e-9);
  }
}

CL_TEST("clock: a connection that was cut and sends again step by step does not turn it back") {
  // Measured over TCP with a way there and back of 80 ms, cut for 1.5 s: the first held-back view comes alone, the
  // second a way there and back later and as late, the others another one later.
  for (const double window : {3.0, 8.0}) {
    const double step = window * 1000 / RATE;
    const auto timeline = base::create<Timeline>(RATE, window);
    double k = 0;
    for (; k * step < 10000; k++) timeline->push(viewAt(k * window), k * step + 40);
    const double cut = k * step;
    const double back = cut + 1580;
    timeline->push(viewAt(k++ * window), back);
    timeline->push(viewAt(k++ * window), back + step * 0.83);
    for (const double ms : {back, back + step * 0.83, back + step * 1.3})
      test::ok(timeline->now(ms) > (ms - 40) * RATE / 1000 - 1,
               base::cat("window ", window, ": the clock says ", timeline->now(ms), " at ", ms, " ms"));
    const double end = back + step * 1.4;
    for (; k * step + 40 <= end; k++) timeline->push(viewAt(k * window), end);
    test::ok(base::abs(timeline->now(end) - (end - 40) * RATE / 1000) < 1,
             base::cat("window ", window, ": in the end ", timeline->now(end), ", not ", (end - 40) * RATE / 1000));
  }
}

CL_TEST("clock: a line that stood still for 2 s does not turn it back") {
  // What was held back comes in one piece, or the first view alone and the others a way there and back later.
  for (const double apart : {0.0, 100.0}) {
    const auto timeline = base::create<Timeline>(RATE, 3);
    for (double k = 0; k <= 100; k++) timeline->push(viewAt(k * 3), k * 100);
    timeline->push(viewAt(303), 12000);
    for (double k = 102; k * 100 <= 12000 + apart; k++) timeline->push(viewAt(k * 3), 12000 + apart);
    test::ok(base::abs(timeline->now(12000 + apart) - (360 + apart * 0.03)) < 0.1, base::cat("the clock says ", timeline->now(12000 + apart)));
    test::ok(timeline->delay(12000 + apart) <= 5.5 + 1e-9, base::cat("delay ", timeline->delay(12000 + apart)));
  }
}

}  // namespace cl::client
