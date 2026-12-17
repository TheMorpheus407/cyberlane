// Keys a package declares: what a manifest may name, and how a press reaches the script. The key is the player's
// input: it arrives as a private event, and what the script does about it passes the level, the switches and the
// hand's priority like everything else.
#include "base/test.h"
#include "script/package.h"
#include "tests/script/helpers.h"
#include "tests/sim/helpers.h"

namespace cl::script {

static base::Ref<sim::Scene> duel();

static base::Array<base::Ref<KeyAction>> KEYS() {
  static thread_local const base::Array<base::Ref<KeyAction>> value = {base::make<KeyAction>({.id = "engage", .key = "Space", .title = "Engage"}),
                                                                       base::make<KeyAction>({.id = "push", .key = "KeyV"})};
  return value;
}

static const std::string PRINT_KEYS = R"lua(local cl = require("cyberlane")
function on_event(ev) if ev.type == "key" then print(ev.action, tostring(ev.down), ev.tick) end end)lua";

static base::Ref<sim::Scene> duel() {
  const auto s = sim::scene();
  sim::place(s, sim::operative(s, 0), 36, 20);
  sim::place(s, sim::operative(s, 2), 40, 20);
  sim::place(s, sim::operative(s, 1), 12, 20);
  sim::place(s, sim::operative(s, 3), 68, 20);
  sim::run(s, 3);
  return s;
}

CL_TEST("keys: a manifest names up to eight actions with a default key each, and nothing else") {
  const auto pkg = packageOf("-- nothing");
  const auto problems = [&](base::Json keys) {
    const auto manifest = pkg->manifest.asObject().clone();
    manifest.set("keys", keys);
    return checkPackage(base::make<ScriptPackage>({.manifest = manifest, .files = pkg->files}));
  };
  test::deepEqual(problems(base::toJson(KEYS())), base::Array<std::string>{});
  test::deepEqual(problems(base::Json{}), base::Array<std::string>{});
  test::equal(problems(base::JsonArray{base::JsonObject{{"id", "Engage"}, {"key", "Space"}}}).length(), 1, "upper case id");
  test::equal(problems(base::JsonArray{base::JsonObject{{"id", "engage"}, {"key", "space bar"}}}).length(), 1, "not a key code");
  test::equal(
      problems(base::JsonArray{base::JsonObject{{"id", "engage"}, {"key", "Space"}}, base::JsonObject{{"id", "engage"}, {"key", "KeyV"}}}).length(),
      1, "listed twice");
  test::equal(problems(base::JsonArray{base::JsonObject{{"id", "engage"}, {"key", "Space"}, {"title", base::repeat("x", 61)}}}).length(), 1,
              "title too long");
  const base::JsonArray actions;
  for (double i = 0; i < MAX_KEY_ACTIONS + 1; i++) {
    actions.push(base::JsonObject{{"id", base::cat("a", i)}, {"key", "KeyQ"}});
  }
  test::equal(problems(actions).length(), 1);
  test::equal(problems("Space").length(), 1);
}

CL_TEST("keys: a press and a release reach the script as private events of the next window, only for declared actions") {
  const auto s = duel();
  const auto sceneLike = base::make<SceneLike>({.ctx = s->ctx, .world = s->world});
  const base::Array<std::string> log;
  const auto host = hostFor(sceneLike, 0, PRINT_KEYS, base::make<HostSetup>({.log = log, .keys = KEYS()}));
  windowFor(sceneLike, host, 0);
  host->deliver(base::make<DeliveredEvent>({.type = DeliveredEventType::key, .action = "engage", .down = true}));
  host->deliver(base::make<DeliveredEvent>({.type = DeliveredEventType::key, .action = "fly", .down = true}));
  host->deliver(base::make<DeliveredEvent>({.type = DeliveredEventType::key, .action = "engage", .down = false}));
  sim::run(s, 3);
  const double tick = s->world->tick;
  windowFor(sceneLike, host, 0);
  test::deepEqual(log, base::Array<std::string>{base::cat("engage\ttrue\t", tick - 3), base::cat("engage\tfalse\t", tick - 3)});
  // A package without keys gets none, whatever the client sends.
  const base::Array<std::string> bare;
  const auto other = hostFor(sceneLike, 2, PRINT_KEYS, base::make<HostSetup>({.log = bare}));
  other->deliver(base::make<DeliveredEvent>({.type = DeliveredEventType::key, .action = "engage", .down = true}));
  windowFor(sceneLike, other, 2);
  test::deepEqual(bare, base::Array<std::string>{});
}

CL_TEST("keys: nothing while paused, at most eight in a window") {
  const auto s = duel();
  const auto sceneLike = base::make<SceneLike>({.ctx = s->ctx, .world = s->world});
  const base::Array<std::string> log;
  const auto host = hostFor(sceneLike, 0, PRINT_KEYS, base::make<HostSetup>({.log = log, .keys = KEYS()}));
  host->setPaused(true);
  host->deliver(base::make<DeliveredEvent>({.type = DeliveredEventType::key, .action = "push", .down = true}));
  host->setPaused(false);
  for (double i = 0; i < 12; i++) {
    host->deliver(base::make<DeliveredEvent>({.type = DeliveredEventType::key, .action = "engage", .down = base::mod(i, 2) == 0}));
  }
  windowFor(sceneLike, host, 0);
  test::equal(log.length(), 8);
  test::ok(log.every([&](std::string l) { return base::startsWith(l, "engage"); }), "the key pressed during the pause is gone");
}

CL_TEST("keys: what a key sets off stays inside the level and behind the hand's priority") {
  const auto s = duel();
  const auto sceneLike = base::make<SceneLike>({.ctx = s->ctx, .world = s->world});
  // The script prints what the host answers to each command it tries.
  const std::string ENGAGE = R"lua(local cl = require("cyberlane")
    local go = false
    function on_event(ev) if ev.type == "key" and ev.down then go = true end end
    function on_window(view)
      if not go then return end
      go = false
      print("move", select(2, cl.move(view.self.x + 5, view.self.y)))
      print("attack", select(2, cl.attack(cl.enemies("operative")[1])))
    end)lua";
  const base::Array<std::string> log;
  const auto shopper = hostFor(sceneLike, 0, ENGAGE, base::make<HostSetup>({.level = AutomationLevel::base_, .log = log, .keys = KEYS()}));
  shopper->deliver(base::make<DeliveredEvent>({.type = DeliveredEventType::key, .action = "engage", .down = true}));
  test::equal(windowFor(sceneLike, shopper, 0)->commands.length(), 0);
  test::deepEqual(log, base::Array<std::string>{"move\tlevel", "attack\tlevel"});

  const base::Array<std::string> held;
  const auto full = hostFor(sceneLike, 2, ENGAGE, base::make<HostSetup>({.log = held, .keys = KEYS()}));
  windowFor(sceneLike, full, 2);
  full->noteManual(base::make<HandCommand>({.type = "move"}));
  full->deliver(base::make<DeliveredEvent>({.type = DeliveredEventType::key, .action = "engage", .down = true}));
  const auto r = windowFor(sceneLike, full, 2);
  test::deepEqual(r->commands.map([&](sim::Command c) { return base::str(CL_GET(c, type)); }), base::Array<std::string>{"attack"},
                  "the attack in range goes out");
  test::deepEqual(held, base::Array<std::string>{"move\thand", "attack"}, "the hand's walk keeps its second");
}

}  // namespace cl::script
