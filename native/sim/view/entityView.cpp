// Fog-filtered per-entity and per-zone view serialization, including disguise/illusion masking and attackCharge privacy.
#include "sim/view/entityView.h"

#include "sim/content/data.h"
#include "sim/programs/blocking.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/systems/vision.h"
#include "sim/world/entity.h"

namespace cl::sim {

static ViewTeam viewTeam(double team);
static base::Null<double> visibleProgramSource(base::Ref<World> world, double team, double id);
static base::Null<std::string> nearestLaneId(base::Ref<MatchContext> ctx, double team, double x, double y);
static double programChargeOf(base::Array<base::Ref<ProgramState>> list, bool own);
static double attackChargeOf(base::Ref<World> world, base::Ref<Entity> e, bool own);
static base::Ref<BuffView> pickupBuff(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> p);

/** The kind of the same name, looked up once for each. */
static EntityViewKind kindInViews(EntityKind kind) {
  static const std::vector<base::Opt<EntityViewKind>> kinds = [] {
    std::vector<base::Opt<EntityViewKind>> out;
    for (const auto& name : base::enumNames<EntityKind>()) out.push_back(base::enumFrom<EntityViewKind>(name));
    return out;
  }();
  return *kinds[static_cast<std::size_t>(kind)];
}

static ViewTeam viewTeam(double team) {
  return team == 0 ? ViewTeam::A : team == 1 ? ViewTeam::B : ViewTeam::N;
}

/** Handle of entity `id` for `team`, or null if the team does not see it right now. */
base::Null<double> visibleAlias(base::Ref<World> world, double team, double id) {
  const auto t = getEntity(world, id);
  return t && !t->removed && seenByTeam(*t, team) ? base::Null<double>(displayAlias(*t, team)) : base::none;
}

/** Handle of a Program or object owner for `team`, suppressing disguised Operatives so no Drone alias claims a Program. */
static base::Null<double> visibleProgramSource(base::Ref<World> world, double team, double id) {
  const auto t = getEntity(world, id);
  if (!t || t->removed || !seenByTeam(*t, team) || isDisguisedFrom(*t, team)) return base::none;
  return displayAlias(*t, team);
}

/** Map lane id whose Drone route passes nearest to `(x, y)` for `team`. */
static base::Null<std::string> nearestLaneId(base::Ref<MatchContext> ctx, double team, double x, double y) {
  const auto routes = ctx->routes.get(team);
  if (!routes || routes->length() == 0) return base::none;
  double bestLane = 0;
  double bestD2 = base::Infinity;
  for (double l = 0; l < routes->length(); l++) {
    const auto r = (*routes)[l];
    for (double i = 0; i < r.length(); i += 2) {
      const auto dx = r[i] - x;
      const auto dy = r[i + 1] - y;
      const auto d2 = dx * dx + dy * dy;
      if (d2 < bestD2) {
        bestD2 = d2;
        bestLane = l;
      }
    }
  }
  return ctx->laneIds.get(bestLane);
}

static double programChargeOf(base::Array<base::Ref<ProgramState>> list, bool own) {
  double max = 0;
  for (double i = 0; i < list.length(); i++) {
    const auto ps = list[i];
    const auto trig = ps->prog->trigger;
    if (trig == base::none) continue;
    double v = 0;
    if (trig->block == "trg.on_attack_hit") {
      const auto every = trig->p["every"].asNumber();
      if (ps->prog->maxCharges > 0) {
        if (ps->charges < 1)
          v = own ? base::max(0, base::min(1, ps->fill)) : 0;
        else
          v = every > 1 ? (ps->nth >= every - 1 ? 1 : own ? base::min(1, ps->nth / (every - 1)) : 0) : 1;
      } else if (every > 1) {
        v = ps->nth >= every - 1 ? 1 : own ? base::min(1, ps->nth / (every - 1)) : 0;
      }
    } else if (trig->block == "trg.chance" && trig->p["on"] == "attack") {
      if (ps->prog->maxCharges > 0 && ps->charges < 1) {
        v = own ? base::max(0, base::min(1, ps->fill)) : 0;
      } else {
        const auto pct = trig->p["pct"].asNumber();
        const auto primed = ps->procAcc + pct >= 1 - 1e-9;
        v = primed ? 1 : own ? base::max(0, base::min(1, ps->procAcc / base::max(1e-6, 1 - pct))) : 0;
      }
    }
    if (v > max) max = v;
  }
  return max;
}

/**
 * Weapon-charge indicator for an Operative. The owning team sees continuous 0..1 progress; visible enemies see
 * strictly binary primed state (1 when an empowered or charged attack will fire on the next attack, 0 otherwise)
 * so private Program `fill` and `charges` never leak.
 */
static double attackChargeOf(base::Ref<World> world, base::Ref<Entity> e, bool own) {
  if (e->kind != EntityKind::operative || e->seat < 0) return 0;
  if (e->statusCount > 0) {
    for (double i = 0; i < world->statuses.length(); i++) {
      const auto s = world->statuses[i];
      if (s->targetId == e->id && s->kind == StatusKind::empower && s->value >= 1 && world->tick < s->until) return 1;
    }
  }
  if (base::bitAnd(e->cc, CC_BREAK) != 0) return 0;
  const auto p = world->players.get(e->seat);
  if (!p) return 0;
  const auto ownCharge = p->programs.length() > 0 ? programChargeOf(p->programs, own) : 0;
  const auto grantedCharge = p->granted.length() > 0 ? programChargeOf(p->granted, own) : 0;
  return ownCharge > grantedCharge ? ownCharge : grantedCharge;
}

/**
 * Statuses on a unit as `team` may see them. A stack's name is given only if the stack belongs to the viewing
 * team or its owner is seen (decision taken in the M2/M3 merge).
 */
base::Array<base::Ref<EffectView>> effectsOf(base::Ref<World> world, base::Ref<Entity> e, double team) {
  if (e->statusCount == 0) return {};
  const base::Array<base::Ref<EffectView>> out{};
  for (const auto& s : world->statuses) {
    if (s->targetId != e->id) continue;
    std::string name = "";
    double value = s->value;
    if (s->kind == StatusKind::buff || s->kind == StatusKind::debuff)
      name = s->stat;
    else if (s->kind == StatusKind::stack) {
      const auto owner = getEntity(world, s->exec->ownerId);
      if (s->exec->team == team || (owner != base::none && !owner->removed && seenByTeam(*owner, team)))
        name = base::slice(s->key, base::lastIndexOf(s->key, ":") + 1);
    } else if (s->kind == StatusKind::dot || s->kind == StatusKind::hot)
      value = 0;
    out.push(base::make<EffectView>({
        .kind = base::str(s->kind),
        .name = name,
        .value = value,
        .ticksLeft = s->until >= FOREVER ? base::none : base::Null<double>(base::max(0, s->until - world->tick)),
        .hostile = s->exec->team != e->team,
    }));
  }
  return out;
}

base::Null<base::Ref<CastingView>> castingOf(base::Ref<World> world, base::Ref<Entity> e) {
  if (e->seat < 0) return base::none;
  const auto p = world->players[e->seat];
  if (p->casting != base::none) {
    const auto point = p->casting->ps->prog->aims[base::min(p->casting->stage, p->casting->ps->prog->aims.length() - 1)]->kind == AimKind::point;
    return base::make<CastingView>({
        .program = p->casting->ps->prog->id,
        .kind = CastingViewKind::windup,
        .ticksLeft = base::max(0, p->casting->endTick - world->tick),
        .x = point ? base::Null<double>(p->casting->c->ax) : base::none,
        .y = point ? base::Null<double>(p->casting->c->ay) : base::none,
    });
  }
  if (p->channel != base::none) {
    return base::make<CastingView>({.program = p->channel->ps->prog->id,
                                    .kind = CastingViewKind::channel,
                                    .ticksLeft = base::max(0, p->channel->endTick - world->tick),
                                    .x = base::none,
                                    .y = base::none});
  }
  return base::none;
}

bool isDisabled(base::Ref<Entity> e) {
  return base::bitAnd(e->cc, CC_HARD) != 0 || base::bitAnd(e->prot, PROT_STASIS) != 0 || (e->dispTicks > 0 && e->dispKind == DISP_PUSH);
}

/** M5: the buffs an Operative holds. They are seen with their holder, like statuses. */
base::Array<base::Ref<BuffView>> buffsOf(base::Ref<World> world, base::Ref<Entity> e) {
  if (e->seat < 0) return {};
  const auto held = world->players[e->seat]->buffs;
  if (held.length() == 0) return {};
  return held.map([&](base::Ref<HeldBuff> b) { return base::make<BuffView>({.name = b->name, .ticksLeft = base::max(0, b->until - world->tick)}); });
}

/** M5: what a pickup would give: the rest of a dropped buff, or the full length of a camp's fresh drop. */
static base::Ref<BuffView> pickupBuff(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> p) {
  const auto ticksLeft = p->buffUntil > 0 ? base::max(0, p->buffUntil - world->tick) : (ctx->rules->buffTicks.get(p->subtype).orElse(0));
  return base::make<BuffView>({.name = p->subtype, .ticksLeft = ticksLeft});
}

/** Vision radius of a unit as a source, as `systems/vision.ts` uses it: living bodies with a vision range. */
double visionOf(base::Ref<Entity> e) {
  if (!e->alive || e->removed || e->kind == EntityKind::projectile || e->kind == EntityKind::pickup || e->kind == EntityKind::zone) return 0;
  return e->vision;
}

base::Ref<EntityView> entityView(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, base::Ref<Entity> e) {
  const auto own = e->team == team;
  const auto disguised = isDisguisedFrom(e, team);
  const auto hideIntent = e->kind == EntityKind::operative && !own;
  const auto hz = ctx->rules->tickRate;
  const auto o = e->obj;
  const auto sourceId = e->kind == EntityKind::projectile || e->kind == EntityKind::sensor ? visibleProgramSource(world, team, e->srcId) : base::none;
  if (disguised) {
    const auto disguisedRule = ctx->rules->drones->types.get(base::enumFrom<DroneType>(e->disguise).orElse(DroneType::melee));
    const auto droneRule = disguisedRule ? *disguisedRule : ctx->rules->drones->types[DroneType::melee];
    const auto growth = ctx->rules->drones->growthPerMinute > 0 ? 1 + ctx->rules->drones->growthPerMinute * (world->tick / (60 * hz)) : 1;
    const auto fakeMax = base::round(droneRule->maxHp * growth);
    const auto fakeHp = base::max(1, base::min(fakeMax, base::round((e->hp / base::max(1, e->maxHp)) * fakeMax)));
    return base::make<EntityView>({
        .id = displayAlias(e, team),
        .kind = EntityViewKind::drone,
        .subtype = e->disguise,
        .team = viewTeam(e->team),
        .x = e->x,
        .y = e->y,
        .radius = droneRule->radius,
        .integrity = fakeHp,
        .maxIntegrity = fakeMax,
        .seat = -1,
        .lane = nearestLaneId(ctx, e->team == 1 ? 1 : 0, e->x, e->y),
        .targetId = base::none,
        .sourceId = base::none,
        .inert = false,
        .shield = 0,
        .moveSpeed = e->speed * hz,
        .effects = base::Array<base::Ref<EffectView>>{},
        .disabled = isDisabled(e),
        .rooted = base::bitAnd(e->cc, CC_ROOT) != 0,
        .casting = base::none,
        .vx = 0,
        .vy = 0,
        .rangeLeft = 0,
        .program = base::none,
        .vision = 0,
        .hidden = false,
        .buffs = base::Array<base::Ref<BuffView>>{},
        .expiresIn = 0,
        .detects = false,
        .attackCharge = 0,
    });
  }
  // Holographic illusions (`wld.decoy`, `wld.clone`) present to enemies strictly from their spawn-time snapshot
  // (never live-reading mutable owner state in fog), while allies always see them as summons.
  if (!own && e->kind == EntityKind::drone && (e->subtype == "decoy" || e->subtype == "clone")) {
    const auto ill = e->obj && e->obj->is<SummonObject>() ? e->obj->as<SummonObject>()->illusion : base::none;
    if (ill) {
      const auto fakeMax = ill->maxHp;
      const auto fakeHp = base::max(1, base::min(fakeMax, base::round(ill->hpFrac * (e->hp / base::max(1, e->maxHp)) * fakeMax)));
      const base::Array<base::Ref<BuffView>> buffs{};
      for (double i = 0; i < ill->buffs.length(); i++) {
        const auto b = ill->buffs[i];
        if (b->until > world->tick) buffs.push(base::make<BuffView>({.name = b->name, .ticksLeft = b->until - world->tick}));
      }
      return base::make<EntityView>({
          .id = e->alias[team],
          .kind = EntityViewKind::operative,
          .subtype = "operative",
          .team = viewTeam(e->team),
          .x = e->x,
          .y = e->y,
          .radius = ill->radius,
          .integrity = fakeHp,
          .maxIntegrity = fakeMax,
          .seat = ill->seat,
          .lane = base::none,
          .targetId = base::none,
          .sourceId = base::none,
          .inert = false,
          .shield = e->shield,
          .moveSpeed = e->speed * hz,
          .effects = effectsOf(world, e, team),
          .disabled = isDisabled(e),
          .rooted = base::bitAnd(e->cc, CC_ROOT) != 0,
          .casting = base::none,
          .vx = 0,
          .vy = 0,
          .rangeLeft = 0,
          .program = base::none,
          .vision = 0,
          .hidden = false,
          .buffs = buffs,
          .expiresIn = 0,
          .detects = false,
          .attackCharge = 0,
      });
    }
  }
  return base::make<EntityView>({
      .id = e->alias[team],
      .kind = kindInViews(e->kind),
      .subtype = e->subtype,
      .team = viewTeam(e->team),
      .x = e->x,
      .y = e->y,
      .radius = e->radius,
      .integrity = e->hp,
      .maxIntegrity = e->maxHp,
      .seat = e->seat,
      .lane = e->kind == EntityKind::drone && e->lane >= 0 ? ctx->laneIds.get(e->lane) : base::none,
      .targetId = hideIntent || e->targetId == 0 ? base::none : visibleAlias(world, team, e->targetId),
      .sourceId = sourceId,
      .inert = e->inert,
      .shield = e->shield,
      .moveSpeed = e->kind == EntityKind::projectile || e->kind == EntityKind::pickup ? 0 : e->speed * hz,
      .effects = effectsOf(world, e, team),
      .disabled = isDisabled(e),
      .rooted = base::bitAnd(e->cc, CC_ROOT) != 0,
      .casting = e->kind == EntityKind::operative ? castingOf(world, e) : base::none,
      .vx = o && o->is<ShotObject>() ? o->as<ShotObject>()->vx * hz : 0,
      .vy = o && o->is<ShotObject>() ? o->as<ShotObject>()->vy * hz : 0,
      .rangeLeft = o && o->is<ShotObject>() ? o->as<ShotObject>()->left : 0,
      .program = o && sourceId.has() ? base::Null<std::string>(CL_GET(*o, exec)->prog->id) : base::none,
      .vision = own ? visionOf(e) : 0,
      .hidden = own && hiddenFromEnemies(world, e),
      .buffs = e->kind == EntityKind::operative ? buffsOf(world, e)
               : e->kind == EntityKind::pickup  ? base::Array<base::Ref<BuffView>>{pickupBuff(ctx, world, e)}
                                                : base::Array<base::Ref<BuffView>>{},
      .expiresIn = e->kind == EntityKind::pickup ? base::max(0, e->expireTick - world->tick) : 0,
      .detects = own && (e->detects || e->trueSight > 0) && visionOf(e) > 0,
      .attackCharge = attackChargeOf(world, e, own),
  });
}

base::Null<base::Ref<ZoneView>> zoneView(base::Ref<World> world, double team, base::Ref<Entity> e) {
  const auto o = e->obj;
  if (!o || !o->is<ZoneObject>()) return base::none;
  const auto zone = o->as<ZoneObject>();
  const auto sourceId = visibleProgramSource(world, team, e->srcId);
  return base::make<ZoneView>({
      .id = e->alias[team],
      .kind = *base::enumFrom<ZoneViewKind>(base::str(zone->mode)),
      .team = viewTeam(e->team),
      .x = e->x,
      .y = e->y,
      .radius = e->radius,
      .ticksLeft = zone->until >= FOREVER
                       ? base::none
                       : base::Null<double>(base::max(0, (zone->mode == ZoneObjectMode::telegraph ? zone->next : zone->until) - world->tick)),
      .follows = zone->followId != 0,
      .stopsMove = *base::enumFrom<ZoneViewStopsMove>(base::str(zone->stopsMove.orElse(Stops::none))),
      .stopsShots = *base::enumFrom<ZoneViewStopsShots>(base::str(zone->stopsShots.orElse(Stops::none))),
      .sourceId = sourceId,
      .program = sourceId.has() ? base::Null<std::string>(zone->exec->prog->id) : base::none,
  });
}

}  // namespace cl::sim
