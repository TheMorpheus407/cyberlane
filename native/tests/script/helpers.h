// Fixtures for the script host's tests: a host for a seat of a staged scene, and running windows through it.
// The scenes themselves come from the rules core's test helpers (a small hand-made map, placing units).
#pragma once

#include <string>

#include "base/base.h"
#include "script/host.h"
#include "script/package.h"
#include "sim/context.h"
#include "sim/types.h"

namespace cl::script {

struct SceneLike {
  base::Ref<sim::MatchContext> ctx;
  base::Ref<sim::World> world;
};
CL_FIELDS(SceneLike, ctx, world);

base::Ref<ScriptInit> initFor(base::Ref<SceneLike> s, double seat);

struct HostSetup {
  base::Opt<AutomationLevel> level = base::none;
  /** Module file name to source. */
  base::Opt<base::Record<std::string>> modules = base::none;
  base::Opt<base::Json> params = base::none;
  base::Opt<base::Ref<HostLimitsPatch>> limits = base::none;
  /** Lines the script prints are appended here. */
  base::Opt<base::Array<std::string>> log = base::none;
  base::Opt<double> seed = base::none;
  /** Key actions of the manifest. */
  base::Opt<base::Array<base::Ref<KeyAction>>> keys = base::none;
};
CL_FIELDS(HostSetup, level, modules, params, limits, log, seed, keys);

base::Ref<ScriptPackage> packageOf(std::string main, base::Ref<HostSetup> setup = base::make<HostSetup>({}));

base::Ref<ScriptHost> hostFor(base::Ref<SceneLike> s, double seat, std::string main, base::Ref<HostSetup> setup = base::make<HostSetup>({}));

/** A host that is not attached to any scene: for tests of the sandbox and of the Lua side alone. */
base::Ref<ScriptHost> bareHost(std::string main, base::Ref<HostSetup> setup = base::make<HostSetup>({}));

/** One window for one seat: the view goes to the script, its commands go to the rules core. */
base::Ref<WindowResult> windowFor(base::Ref<SceneLike> s, base::Ref<ScriptHost> host, double seat);

/** Runs `windows` command windows with the given hosts (seat to host); other seats do nothing. */
void play(base::Ref<SceneLike> s, base::Record<base::Ref<ScriptHost>, double> hosts, double windows);

/** Runs the script once against the current view and returns what it printed. */
base::Array<std::string> printed(std::string main, base::Ref<HostSetup> setup = base::make<HostSetup>({}));

}  // namespace cl::script
