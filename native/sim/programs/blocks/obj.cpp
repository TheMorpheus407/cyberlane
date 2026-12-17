// Resource/recharge boost (st.boost) and orbiting vision Sensors (wld.sensor). Used both by neutral camp buffs
// (M5) and as purchasable Program blocks in BLOCKS, with price terms and counterplay.
#include "sim/programs/blocks/obj.h"
#include "sim/context.h"
#include "sim/math/trig.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "sim/world/grid.h"

namespace cl::sim {

static base::Array<std::string> BOOST_STATS();
static void placeSensor(base::Ref<Rt> rt, base::Ref<Entity> e, base::Ref<SensorObject> s, base::Ref<Entity> owner, bool snap);

/** Stats of `st.boost`. They are shares: 0.5 is half as much again. */
static base::Array<std::string> BOOST_STATS() {
  static thread_local const base::Array<std::string> value = {"resourceRegen", "recharge"};
  return value;
}

base::Ref<BlockSpec> stBoost() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "st.boost",
      .axis = "st",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Raises Bandwidth and Energy regeneration, or the speed of every recharge source, by a share.",
      .note = "Boosts from different blocks add up. `resourceRegen` multiplies Bandwidth and Energy regeneration outside the base bonus; `recharge` "
              "multiplies what every recharge source of the unit's Programs adds. Counterplay: timed boosts end on expiry and can be out-waited; "
              "`recharge` cannot exceed charge caps or bypass cast/resource limits.",
      .helpful = true,
      .params =
          {
              {"stat", base::make<ParamSpecEnum>({.kind = ParamSpecTag::enum_, .values = BOOST_STATS(), .doc = "What is boosted."})},
              {"amount", base::make<ParamSpecNumber>(
                             {.kind = ParamSpecTag::number, .min = 0.01, .max = 5, .unit = "share", .doc = "Share added (1 = twice as fast)."})},
              {"seconds", seconds(0.5, 600, "Duration outside an always-on part.", 5)},
          },
      .slots = {},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(
                rt, x, n, *t, StatusKind::buff,
                base::make<StatusOptions>(
                    {.value = n->p["amount"].asNumber(), .ticks = holdTicks(rt, c, n->p["seconds"].asNumber()), .stat = n->p["stat"].asString()}));
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const auto amount = n->p["amount"].asNumber();
            const auto secs = n->p["seconds"].asNumber();
            if (n->p["stat"].asString() == "resourceRegen") {
              const auto perSecond = pr->stats->bandwidthRegen * pr->k("bandwidthValue") + pr->stats->energyRegen * pr->k("energyValue");
              if (pr->sustained) return amount * perSecond * 60 * pr->k("resourceRegenShare");
              return amount * perSecond * secs * pr->k("buffShare");
            }
            pr->rechargeBoost(n, amount, secs, pr->sustained, env->w);
            const auto floor = amount * pr->k("rechargeBoostBase");
            return pr->sustained ? floor : (floor * secs * pr->k("buffShare")) / (60 * pr->k("fightShare"));
          },
      .sustainable = true,
  });
  return value;
}

/** Body radius of a Sensor in metres. */
constexpr double SENSOR_RADIUS = 0.4;
/** A Sensor further from its place than this is put there at once (its owner was teleported or respawned). */
constexpr double SENSOR_SNAP = 25;

base::Ref<BlockSpec> wldSensor() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "wld.sensor",
      .axis = "wld",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Small flying units circle the owner as vision sources of its team; they see into cover and reveal hidden traps.",
      .note = "Only in the always-on part of a passive or a toggle: the Sensors live until it ends or they are shot down. Counterplay: a Sensor is "
              "always visible when in enemy vision (never hidden by cover), can be shot down by enemy Operatives' basic attacks, and is not replaced "
              "until re-toggled or re-equipped.",
      .params =
          {
              {"count", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                     .min = 1,
                                                     .max = 4,
                                                     .def = 2,
                                                     .integer = true,
                                                     .unit = "sensors",
                                                     .doc = "Number of Sensors, spread evenly on the circle."})},
              {"vision", metres(2, 30, "Vision radius of each Sensor.")},
              {"distance", metres(0.5, 10, "Radius of the circle around the owner.", 4)},
              {"integrity",
               base::make<ParamSpecNumber>(
                   {.kind = ParamSpecTag::number, .min = 1, .max = 5000, .def = 150, .unit = "Integrity", .doc = "Integrity of each Sensor."})},
              {"speed", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                     .min = 1,
                                                     .max = 40,
                                                     .def = 10,
                                                     .unit = "m/s",
                                                     .doc = "How fast a Sensor catches up with its place on the circle."})},
              {"orbitSeconds", seconds(1, 120, "Time of one turn around the owner.", 6)},
          },
      .slots = {},
      .check =
          [](base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string)> err) {
            const auto parent = nodes.get(n->parent);
            if (!parent || (base::indexOf(n->slot, "standing") != 0 && base::indexOf(n->slot, "while") != 0))
              err("wld.sensor belongs in the always-on part of a passive or a toggle");
          },
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            if (!o->alive || !c->hold) return;
            const auto count = n->p["count"].asNumber();
            const base::Array<base::Ref<Entity>> seatSensors{};
            for (const auto& existing : rt->world->entities) {
              if (existing->kind == EntityKind::sensor && !existing->removed && existing->alive && existing->obj &&
                  existing->obj->is<SensorObject>() && existing->obj->as<SensorObject>()->exec->seat == x->seat) {
                seatSensors.push(existing);
              }
            }
            while (seatSensors.length() + count > 8 && seatSensors.length() > 0) {
              const auto old = *seatSensors.shift();
              old->removed = true;
              old->alive = false;
            }
            const auto hz = rt->ctx->rules->tickRate;
            for (double k = 0; k < count; k++) {
              const auto e = addEntity(rt->world, EntityKind::sensor, "sensor", x->team, o->x, o->y);
              e->radius = SENSOR_RADIUS;
              e->maxHp = n->p["integrity"].asNumber();
              e->hp = e->maxHp;
              e->vision = n->p["vision"].asNumber();
              e->detects = true;
              e->srcId = o->id;
              const auto sensor = base::make<SensorObject>({
                  .type = ProgObjectTag::sensor,
                  .exec = x,
                  .node = n->idx,
                  // Whole half degrees, so that the table of math/trig.ts is read exactly.
                  .phase = base::round((720 * k) / count) / 2,
                  .distance = n->p["distance"].asNumber(),
                  .turn = 360 / ((n->p["orbitSeconds"].asNumber()) * hz),
                  .speed = (n->p["speed"].asNumber()) / hz,
              });
              e->obj = ProgObject(sensor);
              placeSensor(rt, e, sensor, o, true);
            }
          },
      .value =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
            const auto count = n->p["count"].asNumber();
            const auto vision = n->p["vision"].asNumber();
            const auto distance = n->p["distance"].asNumber();
            const auto integrity = n->p["integrity"].asNumber();
            const auto speed = n->p["speed"].asNumber();
            const auto orbit = n->p["orbitSeconds"].asNumber();
            const auto effCount = 1 + (count - 1) * pr->k("sensorExtraShare");
            const auto reach = (vision + 0.5 * distance) / 10;
            const auto survive = 0.5 + 1.0 * (integrity / (integrity + pr->k("sensorIntegrityRef")));
            const auto agility = (0.9 + 0.1 * (speed / (speed + 10))) * (0.9 + 0.1 * (6 / (6 + orbit)));
            return (effCount * reach * pr->k("sensorVisionPerMetre") + pr->k("sensorDetectBonus")) * survive * agility;
          },
      .sustainable = true,
  });
  return value;
}

static void placeSensor(base::Ref<Rt> rt, base::Ref<Entity> e, base::Ref<SensorObject> s, base::Ref<Entity> owner, bool snap) {
  const auto angle = s->phase + s->turn * rt->world->tick;
  const auto ux = cosDeg(angle);
  const auto uy = sinDeg(angle);
  // A Sensor stays over open ground in its owner's sight: where a wall is in the way its place moves in toward
  // the owner in quarter steps (a Sensor above a wall would see nothing, sight is traced over the wall grid).
  double reach = s->distance;
  for (double k = 0; k < 4 && !lineClear(rt->ctx->grid, rt->ctx->grid->open, owner->x, owner->y, owner->x + ux * reach, owner->y + uy * reach); k++)
    reach -= s->distance / 4;
  const auto tx = owner->x + ux * reach;
  const auto ty = owner->y + uy * reach;
  const auto dx = tx - e->x;
  const auto dy = ty - e->y;
  const auto d = base::sqrt(dx * dx + dy * dy);
  if (snap || d <= s->speed || d > SENSOR_SNAP) {
    e->x = tx;
    e->y = ty;
  } else {
    e->x += (dx / d) * s->speed;
    e->y += (dy / d) * s->speed;
  }
  const auto g = rt->ctx->grid;
  e->x = base::max(0, base::min(g->width, e->x));
  e->y = base::max(0, base::min(g->height, e->y));
}

/** Sensors fly to their place around their owner; remote wards expire when their timers end. */
void moveSensors(base::Ref<Rt> rt) {
  const auto list = rt->world->entities;
  for (double i = 0; i < list.length(); i++) {
    const auto e = list[i];
    if (e->removed || !e->obj) continue;
    if (e->kind == EntityKind::sensor && e->obj->is<SensorObject>()) {
      const auto owner = getEntity(rt->world, e->srcId);
      if (!owner || !owner->alive || owner->removed) {
        e->removed = true;
        e->alive = false;
        continue;
      }
      placeSensor(rt, e, e->obj->as<SensorObject>(), *owner, false);
    } else if (e->kind == EntityKind::sensor && e->obj->is<WardObject>()) {
      if (rt->world->tick >= e->obj->as<WardObject>()->until) {
        e->removed = true;
        e->alive = false;
      }
    }
  }
}

}  // namespace cl::sim
