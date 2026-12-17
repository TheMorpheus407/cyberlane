// Camps, buffs, pickups, Sensors, the Relay, the Wrecker and its mech as the view shows them, in one shape the
// drawing, the HUD, the minimap and the sounds read (pure, tested in test/objectives.test.ts against views of the
// real core). Everything here comes from the team's own view and from published numbers (the balance the match
// started with); nothing is guessed about what the team does not see:
// - pickups: entities of kind `pickup` (`subtype` the buff, `expiresIn`, `buffs[0].ticksLeft` the time it gives);
//   a pickup that gives less than the buff's full length is the buff of a holder who died (its clock runs on);
// - buffs on Operatives: `buffs` of every seen Operative (`self.buffs` for the own one);
// - Sensors: entities of kind `sensor` (`sourceId` the holder when seen, `detects` on own Sensors);
// - the Relay and the Wrecker: `view.objectives` (public: holder, lock, up, return tick, last take and lane; by
//   sight only: a capture in progress), the Wrecker's Integrity and target from its entity while it is seen;
// - the mech: a Drone of subtype `wrecker`;
// - camps: the view says nothing about camps beyond the neutrals the team sees, so their state is inferred: members
//   in sight (up, fighting), the camp's place in sight and empty (cleared, waiting for its first spawn), a fresh
//   pickup of the camp's buff lying at its post (cleared when the pickup fell), out of sight (the last state seen).
#include "client/game/objectives.h"

#include "base/inexact.h"

namespace cl::client {

static double boostOf(base::Json programs, std::string stat);
static double campOf(base::Ref<sim::MapData> map, base::Ref<sim::EntityView> e);
static base::Opt<double> full(CampRules rules, std::string buff);
static bool isTeam(std::string t);
static base::Array<base::Ref<CarrierState>> carriersOf(double unitId, sim::TeamName team, base::Array<base::Ref<sim::BuffView>> buffs,
                                                       CampRules rules);
static std::string laneName(base::Null<std::string> lane);
static base::Null<base::Ref<sim::Point>> laneMiddle(base::Ref<sim::MapData> map, base::Null<std::string> lane);

base::Array<std::string> BUFFS() {
  static thread_local const base::Array<std::string> value = {"ESCORT", "BITE", "OVERCLOCK"};
  return value;
}

/** The amounts of `st.boost` blocks of a stat anywhere in a buff's Program definitions (0 if none). */
static double boostOf(base::Json programs, std::string stat) {
  double sum = 0;
  base::Fn<void(base::Json)> walk;
  walk = [&](base::Json n) {
    if (n.isArray()) {
      for (const auto& x : n.asArray()) walk(x);
      return;
    }
    if (n.isNull() || n.typeOf() != "object") return;
    const auto o = n.asObject();
    if (o.get("block").orElse({}) == "st.boost" && o.get("stat").orElse({}) == stat && o.get("amount").orElse({}).isNumber())
      sum += o["amount"].asNumber();
    for (const auto& v : o.values()) walk(v);
  };
  walk(programs);
  return sum;
}

/** The rules from a match's balance (the numbers are public: everybody plays with the same file). */
base::Ref<ObjectiveRules> objectiveRules(base::Ref<ObjectiveRulesBalance> balance) {
  const double hz = balance->tickRate;
  const auto t = [&](double s) {
    return base::round(s * hz);
  };
  const base::Record<double> respawnByType = {};
  for (const auto& [type, c] : balance->camps->types.entries())
    if (c->respawnSeconds.has()) respawnByType.set(type, t(*c->respawnSeconds));
  const base::Record<double> buffTicks = {};
  for (const auto& [name, b] : balance->buffs.orElse({}).entries())
    if (b->implemented != false) buffTicks.set(name, t(b->durationSeconds));
  const auto relay = balance->objectives->relay;
  const auto wrecker = balance->objectives->wrecker;
  return base::make<ObjectiveRules>(
      {.tickRate = hz,
       .firstSpawnTicks = t(balance->camps->firstSpawnSeconds),
       .respawnTicks = t(balance->camps->respawnSeconds),
       .respawnByType = respawnByType,
       .pickupTicks = t(balance->camps->pickupSeconds.orElse(30)),
       .buffTicks = buffTicks,
       .relayFirstTick = relay && relay->firstSeconds.has() ? base::Opt<double>(t(*relay->firstSeconds)) : base::none,
       .relayLockTicks = relay && relay->lockSeconds.has() ? base::Opt<double>(t(*relay->lockSeconds)) : base::none,
       .relayCaptureTicks = relay && relay->captureSeconds.has() ? base::Opt<double>(base::max(1, t(*relay->captureSeconds))) : base::none,
       .relayIncomePerSecond = relay ? relay->incomePerSecond : base::none,
       .wreckerLeash = wrecker ? wrecker->leashRange : base::none,
       .wreckerRespawnTicks = wrecker && wrecker->respawnSeconds.has() ? base::Opt<double>(t(*wrecker->respawnSeconds)) : base::none,
       .overclock = balance->buffs && balance->buffs->get("OVERCLOCK")
                        ? base::Opt<base::Ref<ObjectiveRulesOverclock>>(base::make<ObjectiveRulesOverclock>(
                              {.regen = boostOf((*balance->buffs)["OVERCLOCK"]->programs.orElse({}), "resourceRegen"),
                               .recharge = boostOf((*balance->buffs)["OVERCLOCK"]->programs.orElse({}), "recharge")}))
                        : base::none});
}

static double campOf(base::Ref<sim::MapData> map, base::Ref<sim::EntityView> e) {
  double best = -1;
  double bestD = 12;
  map->camps.forEach([&](base::Ref<sim::MapCamp> c, double i) {
    if (c->type != e->subtype) return;
    const double d = base::inexact::hypot(c->x - e->x, c->y - e->y);
    if (d < bestD) {
      bestD = d;
      best = i;
    }
  });
  return best;
}

static base::Opt<double> full(CampRules rules, std::string buff) {
  const auto rulesObjective = rules.tryAs<ObjectiveRules>();
  return rulesObjective && rulesObjective->buffTicks ? rulesObjective->buffTicks->get(buff) : base::none;
}

static bool isTeam(std::string t) {
  return t == "A" || t == "B";
}

/** The buff a pickup gives, and whether it is a dropped one, from its view (pure). */
base::Ref<PickupState> pickupOf(base::Ref<sim::EntityView> e, CampRules rules) {
  const auto first = e->buffs.get(0);
  const double gives = first ? first->ticksLeft : 0;
  const auto length = full(rules, e->subtype);
  // A camp's fresh drop gives the full length; a dropped buff gives what was left, which shrinks while it lies.
  const bool dropped = length.has() ? gives < *length : false;
  const auto rulesObjective = rules.tryAs<ObjectiveRules>();
  const double lies = rulesObjective && base::truthy(rulesObjective->pickupTicks.orElse(0)) ? *rulesObjective->pickupTicks : 900;
  return base::make<PickupState>({.id = e->id,
                                  .buff = e->subtype,
                                  .x = e->x,
                                  .y = e->y,
                                  .expiresIn = e->expiresIn,
                                  .gives = gives,
                                  .dropped = dropped,
                                  .left = base::max(0, base::min(1, e->expiresIn / lies))});
}

static base::Array<base::Ref<CarrierState>> carriersOf(double unitId, sim::TeamName team, base::Array<base::Ref<sim::BuffView>> buffs,
                                                       CampRules rules) {
  return buffs.map([&](base::Ref<sim::BuffView> b) {
    const auto length = full(rules, b->name);
    return base::make<CarrierState>({.unitId = unitId,
                                     .team = team,
                                     .buff = b->name,
                                     .ticksLeft = b->ticksLeft,
                                     .left = base::truthy(length.orElse(0)) ? base::max(0, base::min(1, b->ticksLeft / *length)) : 1});
  });
}

namespace {
struct WorldStateFromViewMembers {
  double n;
  bool fighting;
};
CL_FIELDS(WorldStateFromViewMembers, n, fighting);
}  // namespace

/**
 * The world state of a view. `sees(x, y)`: does the team see that point now (the drawn fog field)? `memory` carries
 * the camps' last known state from one view to the next.
 */
base::Ref<WorldState> worldStateFromView(base::Ref<sim::PlayerView> view, base::Ref<sim::MapData> map, base::Ref<CampMemory> memory, CampRules rules,
                                         base::Fn<bool(double x, double y)> sees, base::Opt<base::Array<base::Ref<ListedCamp>>> listed) {
  const base::Array<base::Ref<PickupState>> pickups = {};
  const base::Array<base::Ref<CarrierState>> carriers = {};
  const base::Array<base::Ref<SensorState>> sensors = {};
  const base::Array<base::Ref<MechState>> mechs = {};
  const base::Map<double, base::Ref<WorldStateFromViewMembers>> members = {};
  const base::Map<double, base::Ref<sim::EntityView>> byId = {};
  for (const auto& e : view->entities) byId.set(e->id, e);
  for (const auto& e : view->entities) {
    if (e->kind == sim::EntityViewKind::pickup) {
      pickups.push(pickupOf(e, rules));
      continue;
    }
    if (e->kind == sim::EntityViewKind::operative && isTeam(base::str(e->team)) && e->buffs.length() > 0)
      for (const auto& carrier : carriersOf(e->id, *base::enumFrom<sim::TeamName>(base::str(e->team)), e->buffs, rules)) carriers.push(carrier);
    if (e->kind == sim::EntityViewKind::sensor && isTeam(base::str(e->team))) {
      sensors.push(base::make<SensorState>({.id = e->id,
                                            .team = *base::enumFrom<sim::TeamName>(base::str(e->team)),
                                            .x = e->x,
                                            .y = e->y,
                                            .holderId = e->sourceId,
                                            .integrity = e->integrity,
                                            .maxIntegrity = e->maxIntegrity,
                                            .detects = e->detects}));
      continue;
    }
    if (e->kind == sim::EntityViewKind::drone && e->subtype == "wrecker" && isTeam(base::str(e->team))) {
      mechs.push(base::make<MechState>({.id = e->id,
                                        .team = *base::enumFrom<sim::TeamName>(base::str(e->team)),
                                        .x = e->x,
                                        .y = e->y,
                                        .lane = e->lane,
                                        .integrity = e->integrity,
                                        .maxIntegrity = e->maxIntegrity}));
      continue;
    }
    if (e->kind != sim::EntityViewKind::neutral || e->subtype == "relay" || e->subtype == "wrecker") continue;
    const double c = campOf(map, e);
    if (c < 0) continue;
    const auto existing = members.get(c);
    const auto m = existing ? *existing : base::make<WorldStateFromViewMembers>({.n = 0, .fighting = false});
    m->n++;
    if (e->targetId != base::none) m->fighting = true;
    members.set(c, m);
  }
  const auto self = view->self;
  const auto ownBuffs = self ? carriersOf(self->id, self->team, self->buffs, rules) : base::Array<base::Ref<CarrierState>>{};

  // The Relay and the Wrecker: public state from `objectives`, the rest only while seen.
  base::Null<base::Ref<RelayState>> relay = base::none;
  base::Null<base::Ref<WreckerState>> wrecker = base::none;
  const base::Array<base::Ref<ObjectiveState>> objectives = {};
  for (const auto& o : view->objectives) {
    if (o->type == sim::ObjectiveViewType::relay && !relay) {
      const auto rulesObjective = rules.tryAs<ObjectiveRules>();
      const auto first = rulesObjective ? rulesObjective->relayFirstTick : base::none;
      relay = base::make<RelayState>({.id = o->id,
                                      .x = o->x,
                                      .y = o->y,
                                      .entityId = o->entityId,
                                      .visible = o->visible,
                                      .up = o->up,
                                      .opensAt = !o->up && first.has() && view->tick < *first ? first : base::none,
                                      .owner = o->owner,
                                      .lockedUntil = o->lockedUntilTick,
                                      .captureRadius = o->captureRadius,
                                      .capturing = o->capturingTeam,
                                      .progress = o->capturingTeam.has() ? base::Null<double>(o->captureProgress) : base::none});
      objectives.push(base::make<ObjectiveState>(
          {.id = o->id, .type = base::str(o->type), .x = o->x, .y = o->y, .entityId = o->entityId, .owner = o->owner, .lane = base::none}));
    } else if (o->type == sim::ObjectiveViewType::wrecker && !wrecker) {
      const auto e = o->visible && o->up ? byId.get(o->entityId) : base::none;
      const auto rulesObjective = rules.tryAs<ObjectiveRules>();
      wrecker = base::make<WreckerState>(
          {.id = o->id,
           .x = o->x,
           .y = o->y,
           .entityId = o->entityId,
           .visible = o->visible,
           .up = o->up,
           .respawnTick = o->respawnTick,
           .lastTakenBy = o->owner,
           .lane = o->lane,
           .leash = rulesObjective && rulesObjective->wreckerLeash.has() ? *rulesObjective->wreckerLeash : 10,
           .seen = e ? base::Null<base::Ref<WreckerStateSeen>>(base::make<WreckerStateSeen>(
                           {.x = e->x, .y = e->y, .integrity = e->integrity, .maxIntegrity = e->maxIntegrity, .targetId = e->targetId}))
                     : base::none});
      objectives.push(base::make<ObjectiveState>(
          {.id = o->id, .type = base::str(o->type), .x = o->x, .y = o->y, .entityId = o->entityId, .owner = o->owner, .lane = o->lane}));
    }
  }

  const auto respawnOf = [&](std::string type) {
    const auto rulesObjective = rules.tryAs<ObjectiveRules>();
    const auto ticks = rulesObjective && rulesObjective->respawnByType ? rulesObjective->respawnByType->get(type) : base::none;
    return ticks.orElse(CL_GET(rules, respawnTicks));
  };
  const auto rulesObjective = rules.tryAs<ObjectiveRules>();
  const base::Null<double> lies = rulesObjective && base::truthy(rulesObjective->pickupTicks.orElse(0)) ? rulesObjective->pickupTicks : base::none;
  const auto camps = map->camps.map([&](base::Ref<sim::MapCamp> c, double i) {
    const auto mem = memory->last.get(c->id);
    const auto seen = members.get(i);
    CampPhase phase = CampPhase::unknown;
    base::Null<double> respawnTick = mem ? mem->respawnTick : base::none;
    const auto given = listed.has() ? listed->find([&](base::Ref<ListedCamp> x) { return x->id == c->id; }) : base::none;
    // A camp's fresh drop lying at its post: the camp fell when the pickup did.
    const auto fresh = c->buff.has() && !c->buff->empty() && lies.has() ? pickups.find([&](base::Ref<PickupState> p) {
      return !p->dropped && p->buff == c->buff && base::inexact::hypot(p->x - c->x, p->y - c->y) < 1.5;
    })
                                                                        : base::none;
    if (given) {
      phase = given->alive ? (seen && seen->fighting ? CampPhase::fighting : CampPhase::up) : CampPhase::cleared;
      respawnTick = given->alive ? base::Null<double>(base::none) : given->respawnTick;
    } else if (seen && seen->n > 0) {
      phase = seen->fighting ? CampPhase::fighting : CampPhase::up;
      respawnTick = base::none;
    } else if (fresh && lies.has()) {
      phase = CampPhase::cleared;
      respawnTick = view->tick - (*lies - fresh->expiresIn) + respawnOf(c->type);
    } else if (sees(c->x, c->y)) {
      if (view->tick < CL_GET(rules, firstSpawnTicks)) {
        phase = CampPhase::waiting;
        respawnTick = CL_GET(rules, firstSpawnTicks);
      } else {
        phase = CampPhase::cleared;
        // Cleared while we watched: it returns a respawn period after its last member was seen.
        if (mem && (mem->phase == CampPhase::up || mem->phase == CampPhase::fighting))
          respawnTick = mem->seenMembersTick + respawnOf(c->type);
        else if (respawnTick.has() && view->tick >= *respawnTick)
          respawnTick = base::none;
      }
    } else {
      const bool before = view->tick < CL_GET(rules, firstSpawnTicks);
      if (!mem || (mem->phase == CampPhase::waiting && !before))
        phase = before ? CampPhase::waiting : CampPhase::unknown;
      else
        phase = mem->phase == CampPhase::fighting ? CampPhase::up : mem->phase;
    }
    memory->last.set(c->id, base::make<CampMemoryLast>({.phase = phase,
                                                        .respawnTick = respawnTick,
                                                        .seenMembersTick = seen && seen->n > 0 ? view->tick : (mem ? mem->seenMembersTick : -1)}));
    return base::make<CampState>(
        {.id = c->id, .type = c->type, .x = c->x, .y = c->y, .phase = phase, .members = seen ? seen->n : 0, .respawnTick = respawnTick});
  });
  return base::make<WorldState>({.tick = view->tick,
                                 .pickups = pickups,
                                 .carriers = carriers,
                                 .ownBuffs = ownBuffs,
                                 .sensors = sensors,
                                 .relay = relay,
                                 .wrecker = wrecker,
                                 .mechs = mechs,
                                 .objectives = objectives,
                                 .camps = camps});
}

// ---------------------------------------------------------------------------------------------------------------
// Announcements

static std::string laneName(base::Null<std::string> lane) {
  return lane.has() && !lane->empty() ? base::cat("the ", *lane, " lane") : "a lane";
}

/** Where a lane's route starts towards the enemy for a team: the minimap pings the lane at its middle. */
static base::Null<base::Ref<sim::Point>> laneMiddle(base::Ref<sim::MapData> map, base::Null<std::string> lane) {
  const auto l = map->lanes.find([&](base::Ref<sim::MapLane> x) { return x->id == lane; });
  if (!l || l->waypoints.length() == 0) return base::none;
  return l->waypoints[base::floor(l->waypoints.length() / 2)];
}

/**
 * The public objective events of a view as announcements (pure). Only `objective` events count: the core sends
 * them to both teams (who holds the Relay, that the Wrecker stands, who took it and where its mech goes); a capture
 * in progress, a fight at the Wrecker or a buff changing hands are never announced.
 */
base::Array<base::Ref<Announcement>> announcementsOf(base::Array<sim::ViewEvent> events, sim::TeamName myTeam, base::Ref<sim::MapData> map) {
  const base::Array<base::Ref<Announcement>> out = {};
  const auto relay = map->objectives.find([&](base::Ref<sim::MapObjective> o) { return o->type == "relay"; });
  const auto pit = map->objectives.find([&](base::Ref<sim::MapObjective> o) { return o->type == "wrecker"; });
  for (const auto& ev : events) {
    const auto evObjective = ev.tryAs<sim::ViewEventObjective>();
    if (!evObjective) continue;
    const bool own = evObjective->team == myTeam;
    if (evObjective->objective == sim::ViewEventObjectiveObjective::relay && evObjective->change == sim::ViewEventObjectiveChange::captured &&
        evObjective->team.has()) {
      out.push(base::make<Announcement>(
          {.text = own ? "Your team holds the Relay" : "The enemy took the Relay",
           .team = evObjective->team,
           .objective = AnnouncementObjective::relay,
           .change = AnnouncementChange::captured,
           .at = relay ? base::make<AnnouncementAt>({.x = relay->x, .y = relay->y}) : base::make<AnnouncementAt>({.x = 0, .y = 0}),
           .lane = base::none,
           .sounds = {base::make<AnnouncementSounds>({.id = own ? "obj_relay_own" : "obj_relay_enemy"})}}));
    } else if (evObjective->objective == sim::ViewEventObjectiveObjective::wrecker && evObjective->change == sim::ViewEventObjectiveChange::spawned) {
      const auto at = pit ? base::make<AnnouncementAt>({.x = pit->x, .y = pit->y}) : base::make<AnnouncementAt>({.x = 0, .y = 0});
      out.push(base::make<Announcement>({.text = "The Wrecker stands in its pit",
                                         .team = base::none,
                                         .objective = AnnouncementObjective::wrecker,
                                         .change = AnnouncementChange::spawned,
                                         .at = at,
                                         .lane = base::none,
                                         .sounds = {base::make<AnnouncementSounds>({.id = "obj_wrecker_spawn"}),
                                                    base::make<AnnouncementSounds>({.id = "wrecker_step", .x = at->x, .y = at->y})}}));
    } else if (evObjective->objective == sim::ViewEventObjectiveObjective::wrecker && evObjective->change == sim::ViewEventObjectiveChange::taken &&
               evObjective->team.has()) {
      const auto middle = laneMiddle(map, evObjective->lane);
      const auto at = middle ? base::make<AnnouncementAt>({.x = middle->x, .y = middle->y})
                             : (pit ? base::make<AnnouncementAt>({.x = pit->x, .y = pit->y}) : base::make<AnnouncementAt>({.x = 0, .y = 0}));
      out.push(base::make<Announcement>({.text = own ? base::cat("Your team took the Wrecker: its mech joins ", laneName(evObjective->lane))
                                                     : base::cat("The enemy took the Wrecker: its mech comes down ", laneName(evObjective->lane)),
                                         .team = evObjective->team,
                                         .objective = AnnouncementObjective::wrecker,
                                         .change = AnnouncementChange::taken,
                                         .at = at,
                                         .lane = evObjective->lane,
                                         .sounds = {base::make<AnnouncementSounds>({.id = own ? "obj_wrecker_own" : "obj_wrecker_enemy"})}}));
    }
  }
  return out;
}

// ---------------------------------------------------------------------------------------------------------------
// The minimap's objective marks

/** What the minimap draws for the objectives, from the world state (pure; seconds from ticks). */
base::Array<MinimapMark> minimapMarks(base::Ref<WorldState> state, double tickRate) {
  const base::Array<MinimapMark> out = {};
  const auto r = state->relay;
  if (r) {
    out.push(base::make<MinimapMarkRelay>(
        {.kind = MinimapMarkTag::relay,
         .x = r->x,
         .y = r->y,
         .owner = r->owner,
         .locked = r->lockedUntil.has(),
         .capturing = r->capturing,
         .progress = r->progress,
         .opensIn = r->opensAt.has() ? base::Null<double>(base::max(0, base::ceil((*r->opensAt - state->tick) / tickRate))) : base::none}));
  }
  const auto w = state->wrecker;
  if (w) {
    out.push(base::make<MinimapMarkWrecker>(
        {.kind = MinimapMarkTag::wrecker,
         .x = w->x,
         .y = w->y,
         .up = w->up,
         .fighting = w->seen && w->seen->targetId.has(),
         .returnsIn = !w->up && w->respawnTick.has() ? base::Null<double>(base::max(0, base::ceil((*w->respawnTick - state->tick) / tickRate)))
                                                     : base::none}));
  }
  for (const auto& p : state->pickups)
    out.push(base::make<MinimapMarkPickup>({.kind = MinimapMarkTag::pickup, .x = p->x, .y = p->y, .buff = p->buff, .dropped = p->dropped}));
  for (const auto& m : state->mechs) out.push(base::make<MinimapMarkMech>({.kind = MinimapMarkTag::mech, .x = m->x, .y = m->y, .team = m->team}));
  return out;
}

/** "1:05", "0:09": a countdown in minutes and seconds (rounded up, never negative). */
std::string clockOf(double ticks, double tickRate) {
  const double s = base::max(0, base::ceil(ticks / tickRate));
  return base::cat(base::floor(s / 60), ":", base::padStart(base::str(base::mod(s, 60)), 2, "0"));
}

}  // namespace cl::client
