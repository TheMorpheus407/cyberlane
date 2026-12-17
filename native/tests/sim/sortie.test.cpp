// The sortie (balance round 3, what a player feels): an Operative that leaves its base walks faster for a few
// seconds, until it takes damage. It shortens the way back after a respawn, a purchase and an Uplink.
#include "base/test.h"
#include "sim/systems/hashState.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

namespace {
struct WalkOutResult {
  double x;
  base::Ref<Scene> s;
};
CL_FIELDS(WalkOutResult, x, s);
}  // namespace

static base::Ref<WalkOutResult> walkOut(base::Ref<SceneOptions> options, double ticks);

static base::JsonObject SORTIE() {
  static thread_local const base::JsonObject value = {{"base", base::JsonObject{{"sortie", base::JsonObject{{"haste", 1}, {"seconds", 8}}}}}};
  return value;
}

static base::Ref<WalkOutResult> walkOut(base::Ref<SceneOptions> options, double ticks) {
  const auto s = scene(options);
  const auto a = operative(s, 0);
  place(s, a, 12, 20);
  send(s, 0, base::make<CommandMove>({.x = 66, .y = 20}));
  run(s, ticks);
  return base::make<WalkOutResult>({.x = a->x, .s = s});
}

CL_TEST("sortie: leaving the base at twice the speed for eight seconds, then at the normal speed") {
  const auto plain = walkOut(base::make<SceneOptions>({}), 240);
  const auto fast = walkOut(base::make<SceneOptions>({.balance = SORTIE(), .sortie = true}), 240);
  // The base disc ends at x 18. Without the rule: 5 m/s for 8 s. With it: 10 m/s until 8 s after the edge.
  test::ok(plain->x > 50 && plain->x < 53, base::cat("without the sortie: ", base::toFixed(plain->x, 1)));
  test::ok(base::abs(operative(plain->s, 0)->speed * 30 - 5) < 1e-9);
  const auto a = operative(fast->s, 0);
  test::equal(a->x, 66, "with it the Operative has arrived");
  const auto mid = walkOut(base::make<SceneOptions>({.balance = SORTIE(), .sortie = true}), 90);
  test::ok(mid->x > 40 && mid->x < 43, base::cat("after three seconds at 10 m/s: ", base::toFixed(mid->x, 1)));
  test::ok(base::abs(operative(mid->s, 0)->speed * 30 - 10) < 1e-9);
  const auto late = walkOut(
      base::make<SceneOptions>(
          {.balance = base::JsonObject{{"base", base::JsonObject{{"sortie", base::JsonObject{{"haste", 1}, {"seconds", 2}}}}}}, .sortie = true}),
      150);
  test::ok(base::abs(operative(late->s, 0)->speed * 30 - 5) < 1e-9, "the clock ran out");
  test::ok(late->x > 48 && late->x < 52, base::cat("two seconds fast after the edge, the rest at 5 m/s: ", base::toFixed(late->x, 1)));
}

CL_TEST("sortie: damage ends it, the base arms it again, and a world without the rule is the world from before") {
  const auto s = scene(base::make<SceneOptions>({.balance = SORTIE(), .sortie = true}));
  const auto a = operative(s, 0);
  const auto b = operative(s, 2);
  place(s, a, 12, 20);
  place(s, b, 60, 30);
  send(s, 0, base::make<CommandMove>({.x = 40, .y = 20}));
  run(s, 45);
  test::ok(base::abs(a->speed * 30 - 10) < 1e-9);
  hit(s, a, 10, b);
  run(s, 2);
  test::ok(base::abs(a->speed * 30 - 5) < 1e-9, "a hit ends the sortie");
  send(s, 0, base::make<CommandMove>({.x = 12, .y = 20}));
  run(s, 200);
  test::ok(base::abs(a->speed * 30 - 10) < 1e-9, "back in the base it is armed again");
  // Off (no entry, or zero seconds) is the same world tick for tick.
  const auto off = walkOut(
      base::make<SceneOptions>({.balance = base::JsonObject{{"base", base::JsonObject{{"sortie", base::JsonObject{{"haste", 1}, {"seconds", 0}}}}}}}),
      120);
  const auto none = walkOut(base::make<SceneOptions>({}), 120);
  test::equal(hashWorld(off->s->world), hashWorld(none->s->world));
}

}  // namespace cl::sim
