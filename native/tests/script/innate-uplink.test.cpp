// The Uplink every Operative holds without buying it (content/balance.json, `innateUplink`), as a script meets
// it: it is in no build, the helper library finds it through the balance data, knows when it is ready, and takes
// the script home with it.
#include <string>

#include "base/test.h"
#include "sim/systems/commands.h"
#include "sim/systems/transaction.h"
#include "sim/view/view.h"
#include "tests/script/helpers.h"
#include "tests/sim/helpers.h"

namespace cl::script {

static const std::string HARNESS =
    R"lua(local function T(name, fn) local ok, err = pcall(fn) print((ok and "ok " or "FAIL ") .. name .. (ok and "" or (" :: " .. tostring(err)))) end)lua";

CL_TEST("innate Uplink in a script: found through the balance data, ready when charged, and the way home") {
  const auto s = sim::scene(base::make<sim::SceneOptions>({.uplink = true}));
  const auto me = sim::operative(s, 0);
  sim::place(s, me, 37.5, 20);
  sim::place(s, sim::operative(s, 1), 8, 24);
  sim::place(s, sim::operative(s, 2), 74, 16);
  sim::place(s, sim::operative(s, 3), 74, 24);
  // Forty seconds for its first charge.
  sim::run(s, 40 * 30 + 3);
  const base::Array<std::string> log;
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0,
                            base::cat(R"lua(
    local retreat = require("cyberlane.retreat")
    local resources = require("cyberlane.resources")
    local track = require("cyberlane.track")
    local cl = require("cyberlane")
    )lua",
                                      HARNESS, R"lua(
    local tracker = track.new(cl.init)
    local n = 0
    local states = {}
    function on_window(view)
      n = n + 1
      tracker:update(view)
      if n == 1 then
        T("retreat.innate_uplink", function()
          assert(retreat.innate_uplink() == "uplink")
          assert(#view.self.build.programs == 0, "it is in nobody's build")
          assert(cl.program("uplink") == nil, "so the build has no definition of it")
          assert(retreat.uplink(view) == "uplink", "and retreat.uplink finds it all the same")
          assert(resources.state(view, "uplink").charges == 1)
          assert(resources.affordable(view, "uplink") and resources.ready(view, "uplink"), "its cost is read from the balance data")
          assert(retreat.can_uplink(view, tracker) == true)
        end)
      end
      states[#states + 1] = retreat.go_home(view, tracker)
    end
  )lua"),
                            base::make<HostSetup>({.log = log}));
  double channelled = 0;
  for (double w = 0; w < 70; w++) {
    const auto view = sim::buildPlayerView(s->ctx, s->world, 0);
    if (view->self->casting && view->self->casting->kind == sim::CastingViewKind::channel) channelled++;
    const auto result = host->onWindow(view);
    for (const auto& cmd : result->commands) sim::submitCommand(s->ctx, s->world, 0, base::toJson(cmd));
    sim::run(s, 3);
  }
  const auto haltReason = host->haltReason();
  test::equal(haltReason, base::none, haltReason ? haltReason->detail : "");
  test::deepEqual(log.filter([&](std::string l) { return !base::startsWith(l, "ok "); }), base::Array<std::string>{});
  test::equal(log.length(), 1);
  // Four seconds of channel are forty windows of three ticks.
  test::ok(channelled >= 36 && channelled <= 42, base::cat("windows spent channelling: ", channelled));
  test::ok(base::abs(me->x - 37.5) > 20, base::cat("at its base after the channel: x = ", me->x));
}

CL_TEST("innate Uplink in a script: where the switch is off there is none, and an Uplink has to be in the build") {
  const auto s = sim::scene();
  const base::Array<std::string> log;
  const auto host = hostFor(base::make<SceneLike>({.ctx = s->ctx, .world = s->world}), 0,
                            base::cat(R"lua(
    local retreat = require("cyberlane.retreat")
    )lua",
                                      HARNESS, R"lua(
    function on_window(view)
      T("no innate Uplink", function()
        assert(retreat.innate_uplink() == nil)
        assert(retreat.uplink(view) == nil)
        assert(#view.self.programs == 0)
      end)
    end
  )lua"),
                            base::make<HostSetup>({.log = log}));
  host->onWindow(sim::buildPlayerView(s->ctx, s->world, 0));
  const auto haltReason = host->haltReason();
  test::equal(haltReason, base::none, haltReason ? haltReason->detail : "");
  test::deepEqual(log, base::Array<std::string>{"ok no innate Uplink"});
}

}  // namespace cl::script
