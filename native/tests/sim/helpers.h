// Shared test fixtures: the real content files, a small hand-made map for staged situations, and helpers to
// place units and to run windows.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/context.h"
#include "sim/systems/commands.h"
#include "sim/types.h"
#include "sim/view/types.h"

namespace cl::sim {

base::Ref<BalanceData> loadBalance();

base::Ref<MapData> loadMap(std::string id);

base::Record<base::Ref<ModeData>> loadModes();

/**
 * A small test map, 80 m by 40 m. One lane along y = 20 (12 m wide) between two bases, an alley above it
 * (y = 6) that is joined to the lane at x = 34 and x = 46 and separated from it by a wall in between, a cover
 * patch at (40, 24) and one camp of strays at (40, 6). Structures per team: Core, Gate, outer Node.
 */
base::Ref<MapData> tinyMap();

struct Scene {
  base::Ref<MatchContext> ctx;
  base::Ref<World> world;
};
CL_FIELDS(Scene, ctx, world);

struct SceneOptions {
  base::Opt<base::Ref<MapData>> map = base::none;
  base::Opt<double> teamSize = base::none;
  base::Opt<double> windowTicks = base::none;
  /** Patch on top of balance.json. */
  base::Opt<base::Record<base::Json>> balance = base::none;
  /** Drone waves are off unless this is true, so that staged situations stay undisturbed. */
  base::Opt<bool> waves = base::none;
  /** Towers and Cores do not shoot unless this is true. */
  base::Opt<bool> armedStructures = base::none;
  /**
   * Operatives start without the innate Uplink unless this is true (content/balance.json, `innateUplink`): a
   * staged situation begins with the builds the test gives it, whatever the file ships.
   */
  base::Opt<bool> uplink = base::none;
  /** The sortie out of the base (content/balance.json, `base.sortie`) is off unless this is true, for the same reason. */
  base::Opt<bool> sortie = base::none;
  /**
   * Operatives without an order do nothing unless this is true (content/balance.json, `operative.guard`), for the
   * same reason: in a staged situation only what the test orders happens.
   */
  base::Opt<bool> guard = base::none;
};
CL_FIELDS(SceneOptions, map, teamSize, windowTicks, balance, waves, armedStructures, uplink, sortie, guard);

base::Ref<Scene> scene(base::Ref<SceneOptions> options = base::make<SceneOptions>({}));

base::Ref<Entity> operative(base::Ref<Scene> s, double seat);

base::Ref<Entity> structure(base::Ref<Scene> s, std::string mapId);

/** Puts an entity at a position, standing still, and refreshes vision. */
void place(base::Ref<Scene> s, base::Ref<Entity> e, double x, double y);

/** Parks every Operative far apart in its own base unless a test places it elsewhere. */
void run(base::Ref<Scene> s, double ticks);

/** Submits a command and returns whether it was accepted into the buffer. */
bool send(base::Ref<Scene> s, double seat, Command cmd);

/** Runs until the next window boundary has been passed, so that buffered commands have been applied. */
void runUntilApplied(base::Ref<Scene> s);

double seconds(base::Ref<Scene> s, double n);

// Deals damage to an entity as if `attacker` had hit it; the death, if any, is resolved by the next step.
void hit(base::Ref<Scene> s, base::Ref<Entity> target, double amount, base::Ref<Entity> attacker, DamageType type = DamageType::override_,
         base::Opt<SourceKind> sourceKind = base::none);

base::Ref<PlayerView> view(base::Ref<Scene> s, double seat);

// Handle under which `e` appears in the views of the team of `seat`; 0 if that team has never seen it.
double aliasFor(base::Ref<Scene> s, double seat, base::Ref<Entity> e);

// Sends an attack command from `seat` against `target` and runs until it has been applied.
void orderAttack(base::Ref<Scene> s, double seat, base::Ref<Entity> target, bool allowOwn = false);

// Private events of a seat in the current window, by type.
base::Array<base::Record<base::Json>> privateEvents(base::Ref<Scene> s, double seat, std::string type);

}  // namespace cl::sim
