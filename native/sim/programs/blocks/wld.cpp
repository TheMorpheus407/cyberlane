// World objects (wld.*): zones, auras and traps. They are entities, so they pass through the vision filter like
// everything else. A live zone reserves the price of the Program that made it (systems/transaction.ts).
#include "sim/programs/blocks/wld.h"
#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/programs/zones.h"

namespace cl::sim {

static base::Ref<FxCtx> placeOf(base::Ref<Rt> rt, base::Ref<FxCtx> c);
static base::Ref<FxCtx> placeAt(base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c);

/** Where a world object is put: on the unit hit, else at the place of the event. */
static base::Ref<FxCtx> placeOf(base::Ref<Rt> rt, base::Ref<FxCtx> c) {
  const auto k = childCtx(c);
  const auto t = liveUnit(rt, c->targetId);
  if (t) {
    k->x = t->x;
    k->y = t->y;
  }
  k->targetId = 0;
  return k;
}

base::Ref<BlockSpec> wldZone() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "wld.zone",
      .axis = "wld",
      .tier = 1,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Persistent area that applies its effects to the units inside on every pulse. With `follow` it is an aura on the owner.",
      .note =
          "Placed on the unit hit, else at the place of the event (the owner at cast level; use del.circle with `atPoint` for a zone at a target "
          "point). The first pulse comes at once. An aura ends when its owner dies. In the always-on part of a passive or a toggle it has no end.",
      .params =
          {
              {"radius", metres(0.5, 12, "Radius of the area.")},
              {"seconds", seconds(0.5, 60, "Lifetime.", 3)},
              {"interval", seconds(0.25, 5, "Time between two pulses.", 0.5)},
              {"follow", base::make<ParamSpecBool>({.def = false, .doc = "The area stays centred on the owner (an aura)."})},
              {"side", SIDE()},
              {"affects", AFFECTS()},
          },
      .slots = {{"effects", unitSlot("what happens to each unit inside on every pulse", true)}},
      .multiplicity =
          [](base::Ref<CNode> n, std::string /*slot*/, base::Array<base::Ref<CNode>> /*nodes*/) {
            // Pulses over its lifetime, each on up to 8 units (a bound for the expansion check, not a rule).
            return base::ceil(n->p["seconds"].asNumber() / n->p["interval"].asNumber()) * 8;
          },
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            const auto follow = n->p["follow"].asBool();
            if (follow && !o->alive) return;
            if (!claimSingleSpawn(rt, x, n, c)) return;
            if (!c->hold) enforceZoneCap(rt, x->seat, x->prog->id, n->idx, 3);
            const auto k = placeOf(rt, c);
            if (follow) {
              k->x = o->x;
              k->y = o->y;
            }
            k->hold = false;
            const auto extra = follow && o->kind == EntityKind::operative ? base::max(0, o->radius - rt->ctx->rules->operative->radius) : 0;
            spawnZone(rt, x, n, k,
                      base::make<ZoneOptions>({
                          .mode = ZoneOptionsMode::zone,
                          .radius = n->p["radius"].asNumber() + extra,
                          .ticks = c->hold ? FOREVER : ticksOf(rt, n->p["seconds"].asNumber()),
                          .first = 0,
                          .interval = ticksOf(rt, n->p["interval"].asNumber()),
                          .followId = follow ? o->id : 0,
                          .revealRange = 0,
                      }));
          },
      .price =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const auto extra = n->p["follow"].truthy() ? base::max(0, pr->stats->radius - pr->rules->operative->radius) : 0;
            const auto radius = n->p["radius"].asNumber() + extra;
            const auto interval = n->p["interval"].asNumber();
            const auto secs = n->p["seconds"].asNumber();
            const auto units = areaTargets(pr, 3.14159265 * radius * radius) * affectsFactor(pr, n);
            double pulses = base::NaN;
            // Pulses a unit would take if it could not leave. Only a zone on the ground that enemies walk out of has
            // more of these than it is priced for.
            double fullPulses = 0;
            if (pr->sustained) {
              // Always on: pulses per minute while units of value are inside.
              pulses = (60 / interval) * pr->k("auraUptime");
            } else if (n->p["follow"].truthy()) {
              // The owner carries the area to its targets.
              pulses = (secs * pr->k("auraEngagement")) / interval;
            } else if (n->p["side"].asString() == "ally") {
              // Allies stand in a helpful area on purpose.
              pulses = (secs * pr->k("allyZoneStay")) / interval;
            } else {
              // A unit inside walks out as soon as it can; the rest of the lifetime denies the area. What walking out
              // takes away is handed to the control synergy like the dodged part of a skillshot: control anywhere in the
              // build, the zone's own included, keeps units inside and wins it back (price.ts).
              const auto exposed = base::min(secs, pr->reaction + (radius + pr->k("refTargetRadius")) / pr->k("refTargetSpeed"));
              pulses = (exposed + pr->k("zoneDenial") * (secs - exposed)) / interval;
              fullPulses = secs / interval;
            }
            pulses = base::max(1, pulses);
            fullPulses = base::max(pulses, fullPulses);
            // Drones do not walk out: on a wave a zone pulses for its whole lifetime (an aura for the time it is carried).
            const auto area = 3.14159265 * radius * radius;
            const auto wavePulses = pr->sustained ? pulses : n->p["follow"].truthy() ? pulses : secs / interval;
            const auto baseW = env->w > 0 ? env->w : env->fire;
            const auto baseWFull = env->wFull > 0 ? env->wFull : env->fire;
            const auto baseN = env->n > 0 ? env->n : env->fire;
            // A persistent ground zone lingers after spawning (and outer deliveries touching Drones spawn it reliably),
            // so wrapping wld.zone inside a delayed del.circle cannot stack a full dodge discount on top of zoneDenial.
            const auto persistentFloor = !pr->sustained && !n->p["follow"].truthy() ? 0.72 : 0;
            const auto effW = base::max(baseW, baseWFull * persistentFloor);
            const auto inside = base::make<PriceEnv>({
                .w = effW * units * pulses,
                .wFull = baseWFull * units * fullPulses,
                .rel = env->rel,
                .gate = fullPulses > pulses && env->gate < 0 ? n->idx : env->gate,
                .self = false,
                .every = interval,
                .cast = env->cast,
                .n = baseN * units * pulses,
                .units = env->units * base::max(1, units),
                .pve = touchesWaves(n) ? env->pve * areaDrones(pr, area) * wavePulses : 0,
                // A structure stays inside for every pulse.
                .siege = touchesStructures(n) ? env->siege * (pr->sustained ? 60 / interval : secs / interval) : 0,
                .fire = env->fire * pulses,
                .condScale = env->condScale,
                .condKeys = env->condKeys,
                .maxRange = n->p["follow"].truthy() ? base::min(env->maxRange, radius) : env->maxRange,
            });
            // What the zone puts on the units inside has its own duration: nothing below this point is held without end.
            const auto holding = pr->holding;
            pr->holding = false;
            const auto v = pr->slot(n, "effects", inside);
            pr->holding = holding;
            // The ground itself. A zone on the ground that threatens Operatives takes the place it lies on for as long
            // as it lasts: whoever stood there leaves, or takes every pulse. That is worth the same whether the pulses
            // are large or small, as long as staying costs enough to make leaving the right answer (`zoneThreat` points
            // for the whole stay); it grows with the lifetime and, up to a point, with the radius.
            if (!pr->sustained && !n->p["follow"].truthy() && n->p["side"].asString() != "ally" && affectsFactor(pr, n) > 0) {
              // What one Operative would take if it stayed for every pulse: the hostile effects of one pulse, as valued
              // on one unit. Read from the effects themselves, so that neither the Drones in the zone nor the size of
              // the teams change it; include hard/root CC threat so rooting ground zones pay full ground denial.
              double pulse = 0;
              for (const auto& k : n->kids.get("effects").orElse(base::Array<double>{})) {
                const auto child = pr->node(k);
                if (!child->spec->hostile.orElse(false)) continue;
                const auto val = child->spec->value ? (*child->spec->value)(pr, child, inside) : 0;
                const auto holdThreat = child->spec->hold ? (*child->spec->hold)(pr, child, inside) * pr->k("stunPerSecond") * 2.5 : 0;
                pulse += base::max(val, holdThreat);
              }
              const auto stay = pulse * fullPulses;
              const auto threat = base::min(1, stay / pr->k("zoneThreat"));
              const auto groundW = base::max(env->w, env->wFull * persistentFloor);
              const auto ground = pr->k("zoneGroundPerSecond") * secs * base::min(1.5, radius / 2) * threat * groundW;
              pr->note(n, "ground denied to Operatives", ground);
              return v + ground;
            }
            return v;
          },
      .sustainable = true,
  });
  return value;
}

base::Ref<BlockSpec> wldTrap() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "wld.trap",
      .axis = "wld",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Object on the ground that goes off on the first enemy unit touching it, after an arming time.",
      .note = "At cast level it is placed at the aim point within `range`. With `revealRange` above 0 enemies see it only from that close (and only "
              "where they have vision). Each Program keeps at most `maxActive` traps; a new one replaces the oldest. When `integrity` is above 0, "
              "enemies can destroy the trap with basic attacks.",
      .params =
          {
              {"range", metres(0, 20, "Placement range at cast level.", 5)},
              {"radius", metres(0.5, 5, "Trigger radius.")},
              {"arm", seconds(0.2, 5, "Time until it can go off.", 1)},
              {"seconds", seconds(5, 300, "Lifetime.", 60)},
              {"revealRange", metres(0, 14, "0 = visible like any object; above 0 enemies see it only from this close.", 0)},
              {"maxActive", base::make<ParamSpecNumber>(
                                {.min = 1, .max = 10, .def = 3, .integer = true, .unit = "", .doc = "Traps of this block that may exist at once."})},
              {"integrity", base::make<ParamSpecNumber>({.min = 0,
                                                         .max = 1000,
                                                         .def = 0,
                                                         .unit = "Integrity",
                                                         .doc = "0 = indestructible; above 0 enemies can attack and destroy the trap."})},
              {"side", base::make<ParamSpecEnum>({.values = {"enemy"}, .def = "enemy", .doc = "Goes off on enemies."})},
              {"affects", AFFECTS()},
          },
      .slots = {{"onTrigger", unitSlot("what happens to the unit that set it off", true)}},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            if (!claimSingleSpawn(rt, x, n, c)) return;
            const auto k = placeAt(rt, n, c);
            const auto live = zonesOfNode(rt, x->seat, x->prog->id, n->idx);
            for (double i = 0; i + n->p["maxActive"].asNumber() <= live.length(); i++) live[i]->removed = true;
            spawnZone(rt, x, n, k,
                      base::make<ZoneOptions>({
                          .mode = ZoneOptionsMode::trap,
                          .radius = n->p["radius"].asNumber(),
                          .ticks = ticksOf(rt, n->p["seconds"].asNumber()),
                          .first = ticksOf(rt, n->p["arm"].asNumber()),
                          .interval = 0,
                          .followId = 0,
                          .revealRange = n->p["revealRange"].asNumber(),
                          .hp = n->p["integrity"].asNumber(),
                      }));
          },
      .price =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            // The enemy has to walk into it. Seen (0), it is avoided; smaller positive revealRange is harder to spot and costs strictly more.
            const auto rr = n->p["revealRange"].asNumber();
            const auto hidden = rr > 0 ? pr->k("trapHidden") * (14 / (14 + rr * 2)) : 0;
            const auto hp = n->p["integrity"].asNumber();
            const auto durable = hp > 0 ? 0.62 + 0.28 * (hp / (hp + 300)) : 1;
            const auto rangeMul = n->atCast ? 0.65 + 0.35 * reach(pr, n->p["range"].asNumber()) : 1;
            const auto radMul = 0.72 + 0.28 * (n->p["radius"].asNumber() / 1.5);
            const auto armMul = 1 / (1 + 0.18 * n->p["arm"].asNumber());
            const auto secs = n->p["seconds"].asNumber();
            const auto durMul = 0.72 + 0.28 * (secs / (secs + 30));
            const auto countMul = 1 + 0.16 * (n->p["maxActive"].asNumber() - 1);
            const auto f = (pr->k("trapFactor") + hidden) * affectsFactor(pr, n) * durable * rangeMul * radMul * armMul * durMul * countMul;
            const auto baseEnv = env->w > 0 ? env : [&] {
              const auto copy = base::make<PriceEnv>(*env);
              copy->w = env->fire;
              copy->wFull = env->wFull > 0 ? env->wFull : env->fire;
              copy->n = env->n > 0 ? env->n : env->fire;
              return copy;
            }();
            const auto presence = 18 * f * baseEnv->w;
            return presence + pr->slot(n, "onTrigger", scale(baseEnv, f));
          },
      .aim = AimKind::point,
  });
  return value;
}

static base::Ref<FxCtx> placeAt(base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c) {
  if (!n->atCast) return placeOf(rt, c);
  const auto k = childCtx(c);
  const auto [px, py] = aimPoint(n, c, n->p["range"].asNumber());
  k->x = px;
  k->y = py;
  k->targetId = 0;
  return k;
}

}  // namespace cl::sim
