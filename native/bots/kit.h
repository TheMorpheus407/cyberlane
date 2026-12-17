// Casting: when a bot uses which of its Programs. A build lists its Programs with a tactic each; once per window
// the first tactic that applies becomes a cast command. Everything is decided from the filtered view.
#pragma once

#include <string>

#include "base/base.h"
#include "bots/brain.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::bots {

/**
 * How a Program is used:
 * - shot: a line skillshot, aimed at where an enemy Operative will be; with `farm` also at Drone waves.
 * - target: cast on an enemy Operative in range (optionally only below a share of its Integrity).
 * - circle: a ground area, aimed like a shot; with `farm` also at Drone waves.
 * - nova: an area around the bot, used when an enemy Operative stands inside.
 * - shield: used when hurt and under fire. heal: used when hurt.
 * - buff: used while attacking an Operative or a structure.
 * - gapclose: a targeted dash onto an enemy the bot wants to fight.
 * - escape: a dash toward the own base while retreating with an enemy near.
 */
CL_ENUM(Tactic, shot, target, circle, nova, shield, heal, buff, gapclose, escape);

struct KitEntry {
  std::string id;
  Tactic use;
  /** Distance to the enemy within which the Program is used (cast range, or radius for a nova). */
  double range;
  /** Shots: metres per second, for leading. Circles: seconds until the hit. */
  base::Opt<double> speed = base::none;
  base::Opt<double> delay = base::none;
  /** Wind-up of the cast in seconds. */
  base::Opt<double> windup = base::none;
  /** Runtime cost, so that the bot does not send casts it cannot pay. */
  base::Opt<double> bandwidth = base::none;
  base::Opt<double> energy = base::none;
  /** shield, heal: own Integrity share below which it is used. target: the enemy's share. */
  base::Opt<double> below = base::none;
  /** Also used on Drone waves while Bandwidth is above 60 %. */
  base::Opt<bool> farm = base::none;
};
CL_FIELDS(KitEntry, id, use, range, speed, delay, windup, bandwidth, energy, below, farm);

/** Remembers where enemy Operatives were, to estimate their velocity. Call once per window. */
void track(base::Ref<Brain> b, base::Ref<sim::PlayerView> view);

/**
 * The cast the bot wants to make in this window, or null. At most one: a cast shares the action of the window
 * with an attack command.
 */
base::Null<sim::Command> castCommand(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Array<base::Ref<KitEntry>> kit);

/** Puts a cast into the commands of a window: it takes the place of an attack command, which shares its slot. */
base::Array<sim::Command> withCast(base::Array<sim::Command> commands, base::Null<sim::Command> cast);

}  // namespace cl::bots
