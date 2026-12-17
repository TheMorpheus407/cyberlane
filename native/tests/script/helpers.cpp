// Fixtures for the script host's tests: a host for a seat of a staged scene, and running windows through it.
// The scenes themselves come from the rules core's test helpers (a small hand-made map, placing units).
#include "tests/script/helpers.h"

#include "sim/content/rules.h"
#include "sim/systems/commands.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"
#include "sim/view/view.h"
#include "tests/sim/helpers.h"

namespace cl::script {

base::Ref<ScriptInit> initFor(base::Ref<SceneLike> s, double seat) {
  const auto p = s->world->players[seat];
  return base::make<ScriptInit>({
      .seat = seat,
      .team = sim::teamName(p->team),
      .slot = p->slot,
      .teamSize = s->ctx->teamSize,
      .tickRate = s->ctx->rules->tickRate,
      .windowTicks = s->ctx->windowTicks,
      .map = base::deepClone(s->ctx->map),
      .balance = base::deepClone(s->ctx->balance),
      .mode = base::make<sim::ModeData>(
          {.maps = {s->ctx->map->id}, .teamSize = s->ctx->teamSize, .windowTicks = s->ctx->windowTicks, .automation = "scripted"}),
      .pricing = sim::DEFAULT_PRICING(),
  });
}

base::Ref<ScriptPackage> packageOf(std::string main, base::Ref<HostSetup> setup) {
  const auto modules = setup->modules.orElse(base::Record<std::string>{});
  const base::JsonObject manifest{
      {"name", "test"}, {"api", 1}, {"automation", base::str(setup->level.orElse(AutomationLevel::full))}, {"modules", base::toJson(modules.keys())}};
  if (setup->keys) manifest.set("keys", base::toJson(*setup->keys));
  const base::Record<std::string> files{{"main.lua", main}};
  files.assign(modules);
  return base::make<ScriptPackage>({.manifest = manifest, .files = base::toJson(files)});
}

base::Ref<ScriptHost> hostFor(base::Ref<SceneLike> s, double seat, std::string main, base::Ref<HostSetup> setup) {
  return createScriptHost(base::make<HostOptions>({
      .package = packageOf(main, setup),
      .params = setup->params,
      .init = initFor(s, seat),
      .seed = setup->seed,
      .limits = setup->limits,
      .onLog = setup->log ? base::Opt<base::Fn<void(std::string)>>([=](std::string line) { (*setup->log).push(line); }) : base::none,
  }));
}

/** A host that is not attached to any scene: for tests of the sandbox and of the Lua side alone. */
base::Ref<ScriptHost> bareHost(std::string main, base::Ref<HostSetup> setup) {
  const auto s = sim::scene();
  return hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0, main, setup);
}

/** One window for one seat: the view goes to the script, its commands go to the rules core. */
base::Ref<WindowResult> windowFor(base::Ref<SceneLike> s, base::Ref<ScriptHost> host, double seat) {
  const auto result = host->onWindow(sim::buildPlayerView(s->ctx, s->world, seat));
  for (const auto& cmd : result->commands) sim::submitCommand(s->ctx, s->world, seat, base::toJson(cmd));
  return result;
}

/** Runs `windows` command windows with the given hosts (seat to host); other seats do nothing. */
void play(base::Ref<SceneLike> s, base::Record<base::Ref<ScriptHost>, double> hosts, double windows) {
  for (double w = 0; w < windows; w++) {
    for (const auto& seat : hosts.keys()) windowFor(s, hosts[seat], seat);
    for (double i = 0; i < s->ctx->windowTicks; i++) sim::step(s->ctx, s->world);
  }
}

/** Runs the script once against the current view and returns what it printed. */
base::Array<std::string> printed(std::string main, base::Ref<HostSetup> setup) {
  const base::Array<std::string> log{};
  const auto s = sim::scene();
  const auto copy = base::make<HostSetup>(*setup);
  copy->log = log;
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0, main, copy);
  const auto check = [&]() {
    const auto halted = host->haltReason();
    if (halted) throw base::Error(halted->detail);
  };
  check();
  host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
  check();
  return log;
}

}  // namespace cl::script
