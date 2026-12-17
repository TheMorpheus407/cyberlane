// What every default bot carries: its persona, its memory, and the helpers that turn decisions into commands.
// Everything is decided from the filtered player view and this memory; a bot never sees the world itself.
#pragma once

#include <string>

#include "base/base.h"
#include "bots/api.h"
#include "bots/geometry.h"
#include "bots/shop.h"
#include "sim/content/data.h"
#include "sim/math/prng.h"
#include "sim/pricing/preview.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::bots {

struct ObjectiveMemory;

struct Persona {
  /** Fraction of Integrity below which the bot walks home. */
  double retreatAt;
  /** Fraction of Integrity at which it leaves the base again. */
  double returnAt;
  /** Metres it keeps behind its front Drone. */
  double standoff;
  /** Above 1 it takes even fights, below 1 it wants an edge. */
  double aggression;
  /** Credits that make it walk home to shop. */
  double shopAt;
  /** Augment ids bought in this order, cyclically. */
  base::Array<std::string> plan;
  /** Finishes its own low Drones so that the enemy gets less for them. */
  bool deny;
};
CL_FIELDS(Persona, retreatAt, returnAt, standoff, aggression, shopAt, plan, deny);

CL_ENUM(BrainMode, field, home);

struct BrainShop {
  double revision;
  double next;
  bool unbound;
  double sentWindow;
  base::Opt<double> freshUntil = base::none;
};
CL_FIELDS(BrainShop, revision, next, unbound, sentWindow, freshUntil);

struct BrainSeen {
  double x;
  double y;
  double tick;
  double vx;
  double vy;
};
CL_FIELDS(BrainSeen, x, y, tick, vx, vy);

struct BrainZoneThreat {
  double damage;
  bool holds;
  bool operatives;
};
CL_FIELDS(BrainZoneThreat, damage, holds, operatives);

struct Brain {
  base::Ref<BotInit> init;
  base::Ref<Persona> persona;
  base::Ref<sim::Prng> prng;
  // The lane the bot is playing right now, its assigned lane, and all lanes of the map by id.
  base::Ref<LaneLine> line;
  std::string homeLane;
  base::Record<base::Ref<LaneLine>> lines;
  base::Ref<sim::Point> spawn;
  BrainMode mode;
  std::string lastKey;
  double lastWindow;
  /** Sideways offset on the lane, so that bots of one lane do not stand on one spot. */
  double lateral;
  // True while the bot is attacking a structure and accepts its fire.
  bool sieging;
  // Handle of the last enemy Operative that hit the bot, and when.
  double attackerId;
  double attackedTick;
  // Per seat: tick until which that player is dead, as far as the public kill feed tells.
  base::Array<double> downUntil;
  /** The public price function, for planning purchases. */
  base::Ref<sim::Preview> preview;
  /** Purchases the bot makes first, in order (Programs and Augments); the persona's plan follows. */
  base::Array<Step> opening;
  /** Shopping memory: the cost of the next step per build revision, and what happened to the last commit. */
  base::Ref<BrainShop> shop;
  /** Where enemy Operatives were seen last, by handle, to lead shots. */
  base::Record<base::Ref<BrainSeen>, double> seen;
  /** Tick of the bot's last cast, so that it does not send two casts for one decision. */
  double castTick;
  /** Id of the Program that takes the bot home (an Uplink), or null. */
  base::Null<std::string> uplink;
  /** What enemy zones do, by owner seat, Program and build size: read once from the public build (dodge.ts). */
  base::Record<base::Ref<BrainZoneThreat>> zoneThreat;
  /** Steps out of everything, whatever it would cost to stay: the reference model of the price function. */
  bool dodgeAll;
  /** M5: what the bot remembers about the neutral objectives (objectives.ts), and whether it plays the jungle. */
  base::Ref<ObjectiveMemory> objectives;
  bool jungle;
};
CL_FIELDS(Brain, init, persona, prng, line, homeLane, lines, spawn, mode, lastKey, lastWindow, lateral, sieging, attackerId, attackedTick, downUntil,
          preview, opening, shop, seen, castTick, uplink, zoneThreat, dodgeAll, objectives, jungle);

struct ObjectiveMemoryMech {
  std::string lane;
  double until;
};
CL_FIELDS(ObjectiveMemoryMech, lane, until);

/** Memory of objectives.ts. */
struct ObjectiveMemory {
  /** Tick before which the Relay is not tried again, and before which the Wrecker is not. */
  double retry;
  double block;
  /** Tick until which a call for the Wrecker stands (0: none), and until which the group waits for its members. */
  double commit;
  double gather;
  /** The lane of the last Wrecker's mech and the tick until which the jungler plays it. */
  base::Null<base::Ref<ObjectiveMemoryMech>> mech;
  /** Pickups in sight that a walk ended short of: the bot leaves them. */
  base::Array<double> unreached;
};
CL_FIELDS(ObjectiveMemory, retry, block, commit, gather, mech, unreached);

/**
 * Id of the Uplink every Operative holds without buying it (content/balance.json, `innateUplink`), or null if
 * that switch is off: then a bot goes home by Uplink only if its build buys one.
 */
base::Null<std::string> innateUplink(base::Ref<BotInit> init);

base::Ref<Brain> createBrain(base::Ref<BotInit> init, bool deny, base::Array<Step> opening = {},
                             base::Opt<base::Array<base::Array<std::string>>> plans = base::none);

// ---- commands ---------------------------------------------------------------------------------------------------

/** The key under which `issue` remembers a move to (x, y). */
std::string moveKey(double x, double y);
/** Sends a command unless the same one was just sent or is visibly still in effect. Keeps the log small. */
base::Array<sim::Command> issue(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, sim::Command cmd);

base::Array<sim::Command> moveTo(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double x, double y);

base::Array<sim::Command> attack(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Union<sim::EntityView, sim::StructureView> target,
                                 bool allowOwn = false);

// ---- memory ----------------------------------------------------------------------------------------------------

// Reads the events of the window into the bot's memory: who shot at it, and who died when.
void observe(base::Ref<Brain> b, base::Ref<sim::PlayerView> view);

// Number of enemy Operatives that are alive right now, from the kill feed.
double enemiesAlive(base::Ref<Brain> b, base::Ref<sim::PlayerView> view);

}  // namespace cl::bots
