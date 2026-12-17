#include "base/host.h"
#include "base/regex.h"
#include "base/test.h"
#include "sim/systems/commands.h"
#include "sim/systems/hashState.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

namespace {
struct PlayResult {
  base::Array<std::string> hashes;
  base::Ref<Scene> scene;
};
CL_FIELDS(PlayResult, hashes, scene);
}  // namespace

static base::Array<Command> script(base::Ref<Scene> s, double window, double seat);
static base::Ref<PlayResult> play(double windows, base::Opt<base::Array<base::Array<base::Ref<CommandEnvelope>>>> record = base::none);

/** A fixed script of commands: every seat walks about, attacks what it is told, and shops. */
static base::Array<Command> script(base::Ref<Scene> s, double window, double seat) {
  const double k = base::mod(window * 7 + seat * 13, 40);
  if (base::mod(window, 20) == seat) {
    const double team = s->world->players[seat]->team;
    const double x = team == 0 ? 20 + k : 60 - k;
    return {base::make<CommandMove>({.x = x, .y = 16 + base::mod(k, 9)})};
  }
  if (base::mod(window, 50) == 10 + seat) {
    return {base::make<CommandCommit>({.build = base::JsonObject{{"augments", base::JsonObject{{"weapon", 1 + base::floor(window / 400)}}}}})};
  }
  if (base::mod(window, 33) == seat) {
    return {base::make<CommandAttack>({.target = 1 + base::mod(k, 14), .allowOwn = base::mod(k, 2) == 0})};
  }
  return {};
}

static base::Ref<PlayResult> play(double windows, base::Opt<base::Array<base::Array<base::Ref<CommandEnvelope>>>> record) {
  const auto s = scene(base::make<SceneOptions>({.waves = true, .armedStructures = true}));
  const base::Array<std::string> hashes;
  for (double w = 0; w < windows; w++) {
    hashes.push(hashWorld(s->world));
    const base::Array<base::Ref<CommandEnvelope>> envelopes;
    for (double seat = 0; seat < s->ctx->seats; seat++) {
      for (const auto& cmd : script(s, w, seat)) {
        const auto env = submitCommand(s->ctx, s->world, seat, base::toJson(cmd));
        if (env) envelopes.push(*env);
      }
    }
    if (record.has()) record->push(envelopes);
    for (double i = 0; i < s->ctx->windowTicks; i++) step(s->ctx, s->world);
  }
  hashes.push(hashWorld(s->world));
  return base::make<PlayResult>({.hashes = hashes, .scene = s});
}

CL_TEST("determinism: the same commands give the same state hash at every window boundary") {
  const auto a = play(1500);
  const auto b = play(1500);
  test::deepEqual(a->hashes, b->hashes);
  test::ok(base::Set<std::string>::from(a->hashes).size() > 1400, "and the state does change from window to window");
  test::ok(a->scene->world->lanes[0]->wavesSpawned >= 4 && a->scene->world->players.some([&](base::Ref<Player> p) { return p->spent > 0; }),
           "the script exercised waves and the shop");
}

CL_TEST("determinism: replaying the recorded envelopes reproduces every hash") {
  const base::Array<base::Array<base::Ref<CommandEnvelope>>> record;
  const auto original = play(900, record);
  const auto s = scene(base::make<SceneOptions>({.waves = true, .armedStructures = true}));
  for (double w = 0; w < record.length(); w++) {
    test::equal(hashWorld(s->world), original->hashes[w], base::cat("window ", w));
    // Through JSON, as a log on disk would be.
    for (const auto& env : base::deepClone(record[w])) resubmitEnvelope(s->ctx, s->world, env);
    for (double i = 0; i < s->ctx->windowTicks; i++) step(s->ctx, s->world);
  }
  test::equal(hashWorld(s->world), original->hashes[record.length()]);
}

CL_TEST("determinism: one changed command changes the hashes from its window on") {
  const base::Array<base::Array<base::Ref<CommandEnvelope>>> record;
  const auto original = play(300, record);
  const auto s = scene(base::make<SceneOptions>({.waves = true, .armedStructures = true}));
  double diverged = -1;
  for (double w = 0; w < record.length(); w++) {
    if (hashWorld(s->world) != original->hashes[w] && diverged < 0) diverged = w;
    for (const auto& env : record[w]) {
      Command cmd = env->cmd;
      if (w == 100 && cmd.is<CommandMove>()) {
        const auto move = base::make<CommandMove>(*cmd.as<CommandMove>());
        move->x += 0.001;
        cmd = move;
      }
      const auto copy = base::make<CommandEnvelope>(*env);
      copy->cmd = cmd;
      resubmitEnvelope(s->ctx, s->world, copy);
    }
    if (w == 100 && record[w].length() == 0) {
      resubmitEnvelope(s->ctx, s->world,
                       base::make<CommandEnvelope>({.seat = 0, .seq = 999, .window = w, .cmd = base::make<CommandMove>({.x = 33, .y = 21})}));
    }
    for (double i = 0; i < s->ctx->windowTicks; i++) step(s->ctx, s->world);
  }
  test::ok(diverged == 100 || diverged == 101, base::cat("hashes differ from window ", diverged));
}

CL_TEST("determinism: a full District world steps identically twice") {
  const auto run = [&]() -> std::string {
    const auto s = scene(base::make<SceneOptions>({.map = loadMap("district"), .teamSize = 4, .waves = true, .armedStructures = true}));
    for (double i = 0; i < 30 * 60 * 3; i++) step(s->ctx, s->world);
    return hashWorld(s->world);
  };
  const std::string first = run();
  const std::string second = run();
  test::equal(first, second);
}

CL_TEST("determinism: the rules core uses no clock, no random source and no forbidden math") {
  static_assert(requires { base::readTextFile(""); }, "node:fs");
  static_assert(requires { base::cat("", "/", ""); }, "node:path");
  static_assert(requires { base::repoPath(""); }, "node:url");
  const auto root = base::repoPath("packages/sim/src");
  // The M1 files by name, so that none of them can silently leave the scan ...
  const base::Array<std::string> known = {
      "context.ts",
      "types.ts",
      "index.ts",
      "content/data.ts",
      "content/rules.ts",
      "math/hash.ts",
      "math/prng.ts",
      "world/entity.ts",
      "world/grid.ts",
      "world/pathfind.ts",
      "world/spatial.ts",
      "world/world.ts",
      "systems/combat.ts",
      "systems/commands.ts",
      "systems/damage.ts",
      "systems/death.ts",
      "systems/drones.ts",
      "systems/economy.ts",
      "systems/events.ts",
      "systems/hashState.ts",
      "systems/jungle.ts",
      "systems/movement.ts",
      "systems/orders.ts",
      "systems/respawn.ts",
      "systems/step.ts",
      "systems/structures.ts",
      "systems/targeting.ts",
      "systems/transaction.ts",
      "systems/vision.ts",
      "view/view.ts",
  };
  // ... and every other source file of the core that exists (Programs, pricing, whatever comes later).
  // readdirSync is not in packages/node-min.d.ts, which this package does not own; it is typed here.
  const auto files = base::readDirRecursive(root)
                         .map([&](std::string f) { return base::split(f, "\\").join("/"); })
                         .filter([&](std::string f) { return base::endsWith(f, ".ts"); })
                         .sort();
  for (const auto& f : known) test::ok(files.includes(f), base::cat(f, " is part of the scan"));
  for (const auto& f : base::Array<std::string>{"programs/runtime.ts", "programs/status.ts", "programs/objects.ts", "programs/validate.ts",
                                                "programs/blocks/del.ts", "pricing/price.ts", "math/trig.ts"}) {
    test::ok(files.includes(f), base::cat(f, " is part of the scan"));
  }
  test::ok(files.length() >= 50, base::cat(files.length(), " source files scanned"));
  const auto allowed = base::Set<std::string>::from(base::Array<std::string>{"sqrt", "abs", "min", "max", "floor", "round", "ceil", "imul"});
  for (const auto& file : files) {
    const auto text = base::readTextFile(base::cat(root, "/", file));
    test::ok(!base::RegExp(R"(Math\.random|Date\.|performance\.|setTimeout|setInterval|process\.|require\(|from "node:)").test(text),
             base::cat(file, ": no clock, randomness or I/O"));
    (void)base::RegExp(R"(Math\.([a-zA-Z0-9]+))", "g").replace(text, [&](base::Array<base::Opt<std::string>> m) {
      test::ok(allowed.has(*m[1]), base::cat(file, ": Math.", *m[1], " is not on the list of exact operations"));
      return *m[0];
    });
    test::ok(!base::RegExp(R"(\*\*)").test(base::RegExp(R"(/\*\*[\s\S]*?\*/)", "g").replace(text, "")), base::cat(file, ": no exponent operator"));
  }
}

}  // namespace cl::sim
