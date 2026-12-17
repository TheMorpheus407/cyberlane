// World zones, telegraphs, traps, barriers, portals, walls, pickups, smoke, brush, and summon/zone caps.
#include "sim/programs/zones.h"
#include "sim/programs/api.h"
#include "sim/programs/blocking.h"
#include "sim/programs/exec.h"
#include "sim/programs/move.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/status.h"
#include "sim/programs/statusHooks.h"
#include "sim/programs/types.h"
#include "sim/types.h"
#include "sim/world/entity.h"

namespace cl::sim {

static void enforceSeatZoneCap(base::Ref<Rt> rt, double seat);
static base::Set<std::string> SEQUENTIAL_MULTI_ANCESTORS();
static bool hasSequentialMultiAncestor(base::Ref<CompiledProgram> prog, double nodeIdx);
static void tickZone(base::Ref<Rt> rt, base::Ref<Entity> e, base::Ref<ZoneObject> z);

static void enforceSeatZoneCap(base::Ref<Rt> rt, double seat) {
  if (seat < 0) return;
  const base::Array<base::Ref<Entity>> live = {};
  for (const auto& e : rt->world->entities) {
    if (e->kind == EntityKind::zone && !e->removed && e->obj && e->obj->is<ZoneObject>() && !CL_GET(*e->obj, exec)->standing &&
        CL_GET(*e->obj, exec)->seat == seat)
      live.push(e);
  }
  while (live.length() >= MAX_ZONES_PER_SEAT) {
    (*live.shift())->removed = true;
  }
}

/** Enforces both a per-node summon cap and the global per-seat summon cap, evicting oldest first. */
void enforceSummonCap(base::Ref<Rt> rt, double seat, std::string progId, double node, double maxPerNode) {
  const base::Array<base::Ref<Entity>> perNode = {};
  const base::Array<base::Ref<Entity>> perSeat = {};
  for (const auto& e : rt->world->entities) {
    if (!e->isSummon || !e->alive || e->removed || !e->obj || !e->obj->is<SummonObject>()) continue;
    if (CL_GET(*e->obj, exec)->seat != seat) continue;
    perSeat.push(e);
    if (CL_GET(*e->obj, exec)->prog->id == progId && CL_GET(*e->obj, node) == node) perNode.push(e);
  }
  while (perNode.length() >= maxPerNode) {
    const auto old = *perNode.shift();
    old->alive = false;
    old->removed = true;
    const double idx = perSeat.indexOf(old);
    if (idx >= 0) perSeat.splice(idx, 1);
  }
  while (perSeat.length() >= MAX_SUMMONS_PER_SEAT) {
    const auto old = *perSeat.shift();
    old->alive = false;
    old->removed = true;
  }
}

/** Enforces a per-node cap on live zones created by `(seat, progId, node)`, evicting oldest first. */
void enforceZoneCap(base::Ref<Rt> rt, double seat, std::string progId, double node, double maxKeep) {
  const auto live = zonesOfNode(rt, seat, progId, node);
  for (double i = 0; i + maxKeep < live.length(); i++) live[i]->removed = true;
}

static base::Set<std::string> SEQUENTIAL_MULTI_ANCESTORS() {
  static thread_local const base::Set<std::string> value = {"del.line", "del.chain", "del.split"};
  return value;
}

static bool hasSequentialMultiAncestor(base::Ref<CompiledProgram> prog, double nodeIdx) {
  const auto node = prog->nodes.get(nodeIdx);
  double p = node ? node->parent : -1;
  while (p >= 0) {
    const auto nd = prog->nodes[p];
    if (nd->block == "del.delay") return false;
    if (SEQUENTIAL_MULTI_ANCESTORS().has(nd->block)) return true;
    p = nd->parent;
  }
  return false;
}

/**
 * Prevents a multi-target delivery (e.g. `del.circle[wld.zone]` or `del.line(hit.pierce)[wld.zone]`) from
 * fanning out N stacked world objects or summons from a single activation.
 */
bool claimSingleSpawn(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, base::Ref<FxCtx> c) {
  if (c->hold) return true;
  const bool crossTick = hasSequentialMultiAncestor(x->prog, n->idx);
  const std::string key =
      crossTick ? base::cat("spawn:", x->prog->id, ":", n->idx) : base::cat("spawn:", x->prog->id, ":", n->idx, ":", rt->world->tick);
  if (base::truthy(x->act->used.get(key).orElse(0))) return false;
  x->act->used.set(key, 1);
  return true;
}

base::Ref<Entity> spawnZone(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<ZoneOptions> o) {
  if (!x->standing) enforceSeatZoneCap(rt, x->seat);
  const auto world = rt->world;
  const auto e = addEntity(world, EntityKind::zone, base::str(o->mode), x->team, c->x, c->y);
  e->radius = o->radius;
  e->srcId = x->ownerId;
  if ((o->mode == ZoneOptionsMode::wall || o->mode == ZoneOptionsMode::trap) && o->hp.has() && *o->hp > 0) {
    e->maxHp = *o->hp;
    e->hp = *o->hp;
  }
  const double until = capUntil(rt, x, o->ticks);
  const auto zone = base::make<ZoneObject>({
      .type = ProgObjectTag::zone,
      .mode = *base::enumFrom<ZoneObjectMode>(base::str(o->mode)),
      .exec = x,
      .node = n->idx,
      .c = childCtx(c),
      .until = until,
      .next = world->tick + o->first,
      .interval = o->interval,
      .followId = o->followId,
      .revealRange = o->revealRange,
  });
  if (o->hp.has() && *o->hp > 0) zone->hp = *o->hp;
  if (o->destX.has() && o->destY.has()) {
    zone->destX = o->destX;
    zone->destY = o->destY;
    zone->bothTeams = o->bothTeams == true;
  }
  if (o->pickupWho.has()) zone->pickupWho = base::enumFrom<ZoneObjectPickupWho>(base::str(*o->pickupWho));
  if (o->mode == ZoneOptionsMode::wall) {
    zone->stopsMove = o->stopsMove.orElse(Stops::all);
    zone->stopsShots = o->stopsShots.orElse(Stops::none);
  }
  if (o->mode == ZoneOptionsMode::barrier) {
    zone->stopsMove = Stops::none;
    zone->stopsShots = Stops::enemy;
  }
  zone->c->targetId = 0;
  e->obj = ProgObject(zone);
  if (until <= world->tick) {
    e->removed = true;
    return e;
  }
  if (o->mode == ZoneOptionsMode::barrier)
    world->barriers.push(e);
  else if (o->mode == ZoneOptionsMode::wall)
    world->tempWalls.push(e);
  else if (o->mode == ZoneOptionsMode::smoke)
    world->smokes.push(e);
  else if (o->mode == ZoneOptionsMode::brush)
    world->brushes.push(e);
  return e;
}

/** Zones of an execution (to end a toggle or an always-on passive). */
void removeZonesOf(base::Ref<Rt> rt, base::Ref<Exec> x) {
  for (const auto& e : rt->world->entities) {
    if (e->kind == EntityKind::zone && e->obj && CL_GET(*e->obj, exec) == x) e->removed = true;
    // Sensors (wld.sensor) belong to their always-on part like an aura does.
    if (e->kind == EntityKind::sensor && e->obj && CL_GET(*e->obj, exec) == x) {
      e->removed = true;
      e->alive = false;
    }
  }
}

/** Number of live zones created by a node of a Program of a player, oldest first. */
base::Array<base::Ref<Entity>> zonesOfNode(base::Ref<Rt> rt, double seat, std::string programId, double node) {
  const base::Array<base::Ref<Entity>> out = {};
  for (const auto& e : rt->world->entities) {
    if (e->kind != EntityKind::zone || e->removed || !e->obj) continue;
    if (CL_GET(*e->obj, exec)->seat == seat && CL_GET(*e->obj, exec)->prog->id == programId && CL_GET(*e->obj, node) == node) out.push(e);
  }
  return out;
}

static void tickZone(base::Ref<Rt> rt, base::Ref<Entity> e, base::Ref<ZoneObject> z) {
  const auto world = rt->world;
  if (z->followId != 0) {
    const auto f = getEntity(world, z->followId);
    if (!f || !f->alive || f->removed) {
      e->removed = true;
      return;
    }
    e->x = f->x;
    e->y = f->y;
  }
  if (world->tick >= z->until) {
    e->removed = true;
    return;
  }
  if (z->mode == ZoneObjectMode::barrier || z->mode == ZoneObjectMode::wall || z->mode == ZoneObjectMode::smoke || z->mode == ZoneObjectMode::brush)
    return;
  if (z->mode == ZoneObjectMode::time_stop) {
    if (world->tick < z->next) return;
    z->next += z->interval;
    const auto node = z->exec->prog->nodes[z->node];
    const auto units = unitsInCircle(rt, e->x, e->y, e->radius);
    const bool freezeAllies = z->bothTeams == true;
    for (double i = 0; i < units.length(); i++) {
      const auto u = units[i];
      if (!u->alive || !controllable(u) || u->id == z->exec->ownerId) continue;
      if (u->team == e->team) {
        if (!freezeAllies) continue;
        addStatus(rt, z->exec, node, u, StatusKind::stasis, base::make<StatusOptions>({.value = 1, .ticks = z->interval + 2}));
      } else {
        if (isCcImmune(u)) continue;
        if (z->blocked && z->blocked->indexOf(u->id) >= 0) continue;
        if (consumeSpellShield(rt, u, z->exec)) {
          if (!z->blocked.has()) z->blocked = base::Array<double>{};
          z->blocked->push(u->id);
          continue;
        }
        addStatus(rt, z->exec, node, u, StatusKind::time_stop, base::make<StatusOptions>({.value = 1, .ticks = z->interval + 2}));
      }
    }
    return;
  }
  if (z->mode == ZoneObjectMode::pickup) {
    if (world->tick < z->next) return;
    const auto node = z->exec->prog->nodes[z->node];
    const auto units = unitsInCircle(rt, e->x, e->y, e->radius);
    const ZoneObjectPickupWho who = z->pickupWho.orElse(ZoneObjectPickupWho::ally);
    for (double i = 0; i < units.length(); i++) {
      const auto u = units[i];
      if (u->kind != EntityKind::operative || !u->alive) continue;
      if (who == ZoneObjectPickupWho::self && u->id != z->exec->ownerId) continue;
      if (who == ZoneObjectPickupWho::ally && u->team != e->team) continue;
      const auto c = hitCtx(z->c, u);
      c->x = e->x;
      c->y = e->y;
      run(rt, z->exec, node, "onPickup", c);
      e->removed = true;
      return;
    }
    return;
  }
  if (z->mode == ZoneObjectMode::portal) {
    if (!z->destX.has() || !z->destY.has() || world->tick < z->next) return;
    const auto node = z->exec->prog->nodes[z->node];
    const auto units = unitsInCircle(rt, e->x, e->y, e->radius);
    for (double i = 0; i < units.length(); i++) {
      const auto u = units[i];
      if (u->kind != EntityKind::operative || !u->alive) continue;
      if (!z->bothTeams.orElse(false) && u->team != e->team) continue;
      if (base::bitAnd(u->cc, base::bitOr(CC_GROUND, CC_HARD)) != 0 || base::bitAnd(u->prot, PROT_STASIS) != 0) continue;
      if (findStatus(rt, u->id, "portal_cd")) continue;
      const auto [lx, ly] = landingPoint(rt, u, *z->destX, *z->destY);
      relocate(rt, u, lx, ly);
      addStatus(rt, z->exec, node, u, StatusKind::portal_cd, base::make<StatusOptions>({.value = 1, .ticks = ticksOf(rt, 2), .key = "portal_cd"}));
    }
    return;
  }
  if (world->tick < z->next) return;
  const auto node = z->exec->prog->nodes[z->node];
  const auto c = childCtx(z->c);
  c->x = e->x;
  c->y = e->y;
  const auto units = unitsInCircle(rt, e->x, e->y, e->radius);
  if (z->mode == ZoneObjectMode::zone) {
    z->next += z->interval;
    auto pulseExec = z->exec;
    if (z->exec->standing) {
      const auto ownerPlayer = world->players.get(z->exec->seat);
      pulseExec = base::make<Exec>({
          .id = world->nextExecId++,
          .seat = z->exec->seat,
          .team = z->exec->team,
          .ownerId = z->exec->ownerId,
          .prog = z->exec->prog,
          .kind = z->exec->kind,
          .standing = false,
          .act = base::make<Activation>({.id = world->nextExecId++, .used = {}}),
          .augments = ownerPlayer ? ownerPlayer->build->augments.clone() : z->exec->augments.clone(),
      });
      if (z->exec->granted.orElse(false)) pulseExec->granted = true;
      if (ownerPlayer && !z->exec->granted.orElse(false)) {
        for (double i = 0; i < units.length(); i++) {
          if (accepts(pulseExec, node, units[i])) {
            recordUsedLock(rt, *ownerPlayer, z->exec->prog);
            break;
          }
        }
      }
    }
    runOnUnits(rt, pulseExec, node, "effects", c, units);
  } else if (z->mode == ZoneObjectMode::telegraph) {
    runOnUnits(rt, z->exec, node, "effects", c, units);
    run(rt, z->exec, node, "atPoint", c);
    e->removed = true;
  } else {
    // A trap goes off on the first accepted unit that touches it (lowest id if several arrive together).
    for (double i = 0; i < units.length(); i++) {
      if (!accepts(z->exec, node, units[i])) continue;
      run(rt, z->exec, node, "onTrigger", hitCtx(c, units[i]));
      e->removed = true;
      return;
    }
  }
}

/** One step for every zone, in id order. */
void tickZones(base::Ref<Rt> rt) {
  const auto list = rt->world->entities;
  const double n = list.length();
  for (double i = 0; i < n; i++) {
    const auto e = list[i];
    if (e->kind == EntityKind::zone && !e->removed && e->obj && e->obj->is<ZoneObject>()) tickZone(rt, e, e->obj->as<ZoneObject>());
  }
}

}  // namespace cl::sim
