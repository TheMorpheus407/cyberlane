// Movement blocks (mob.*). They move the owner. Mobility is priced as a defence: every use can take the owner
// out of something that would otherwise have hit (spec v3 section 8).
#include "sim/programs/blocks/mob.h"
#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/move.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/status.h"
#include "sim/programs/statusHooks.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

static std::tuple<double, double> goal(base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Entity> o);

/** The point a movement block heads for: the aim of the cast at cast level, else the place of the parent event. */
static std::tuple<double, double> goal(base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Entity> o) {
  const auto toward = n->p.get("toward");
  if (toward.has() && toward->asString() == "target") {
    const auto t = liveUnit(rt, c->targetId != 0 ? c->targetId : c->aimId);
    if (t) return {t->x, t->y};
  }
  if (n->atCast) return {c->ax, c->ay};
  return c->targetId == o->id ? std::tuple{c->ax, c->ay} : std::tuple{c->x, c->y};
}

base::Ref<BlockSpec> mobDash() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "mob.dash",
      .axis = "mob",
      .tier = 1,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Fast move of the owner over a distance: toward the aim, toward the unit hit or targeted, or away from the aim.",
      .note = "Walls stop it. Not possible while rooted or stunned. Toward a unit it ends at contact (mob.dash_to_unit of the survey is `toward: "
              "target`).",
      .params =
          {
              {"distance", metres(1, 15, "Largest distance covered.")},
              {"speed", base::make<ParamSpecNumber>({
                            .kind = ParamSpecTag::number,
                            .min = 10,
                            .max = 60,
                            .def = 30,
                            .unit = "m/s",
                            .doc = "Speed of the dash.",
                        })},
              {"toward", base::make<ParamSpecEnum>({
                             .kind = ParamSpecTag::enum_,
                             .values = {"aim", "target", "away"},
                             .def = "aim",
                             .doc = "Direction: the aim point, the unit, or straight away from the aim point.",
                         })},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            if (!o->alive || disabled(o) || base::bitAnd(o->cc, CC_ROOT) != 0) return;
            const auto [gx, gy] = goal(rt, n, c, o);
            double dx = gx - o->x;
            double dy = gy - o->y;
            double d = base::sqrt(dx * dx + dy * dy);
            if (d < 1e-6) {
              dx = c->dx;
              dy = c->dy;
              d = 1;
            }
            double distance = n->p["distance"].asNumber();
            double towardId = 0;
            if (n->p["toward"].asString() == "away") {
              dx = -dx;
              dy = -dy;
            } else if (n->p["toward"].asString() == "target") {
              const auto t = liveUnit(rt, c->targetId != 0 ? c->targetId : c->aimId);
              if (t) {
                distance = base::min(distance, base::max(0, d - t->radius - o->radius));
                towardId = t->id;
              }
            }
            displace(rt, o, dx / d, dy / d, distance, n->p["speed"].asNumber(), DISP_DASH, towardId, true);
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) -> double {
        // A slow dash is easier to follow and to hit; above 30 m/s extra speed keeps smooth diminishing value.
        const double quick = speedFactor(n->p["speed"].asNumber(), pr->k("dashSlowShare"));
        // A dash that can only go to a unit, or only away from the aim, is less of an escape than one that goes anywhere.
        const double free = n->p["toward"].asString() == "target" ? pr->k("dashToTarget")
                            : n->p["toward"].asString() == "away" ? pr->k("dashAway")
                                                                  : 1;
        return pr->k("mobilityPerMetre") * n->p["distance"].asNumber() * pr->k("dashFactor") * quick * free;
      },
      .aim = AimKind::point,
      .groundMobility = true,
  });
  return value;
}

base::Ref<BlockSpec> mobBlink() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "mob.blink",
      .axis = "mob",
      .tier = 1,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Instant reposition of the owner toward the aim, through walls and units.",
      .note = "When aimed into a wall, lands just beyond it if in range, otherwise short. Works while rooted, not while stunned. "
              "Homing shots keep following (spec v3 section 7).",
      .params =
          {
              {"distance", metres(1, 15, "Largest distance covered.")},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            if (!o->alive || disabled(o)) return;
            const auto [gx, gy] = goal(rt, n, c, o);
            const double dx = gx - o->x;
            const double dy = gy - o->y;
            const double d = base::sqrt(dx * dx + dy * dy);
            if (d < 1e-6) return;
            const double distance = n->p["distance"].asNumber();
            const double reach = base::min(d, distance);
            const auto [lx, ly] = landingPoint(rt, o, o->x + (dx / d) * reach, o->y + (dy / d) * reach, distance - reach);
            relocate(rt, o, lx, ly, true);
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) -> double {
        return pr->k("mobilityPerMetre") * n->p["distance"].asNumber() * pr->k("blinkFactor");
      },
      .aim = AimKind::point,
  });
  return value;
}

base::Ref<BlockSpec> mobLeap() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "mob.leap",
      .axis = "mob",
      .tier = 1,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Jump of the owner toward the aim, over walls and units, with a travel time.",
      .note = "When aimed into a wall, lands just beyond it if in range, otherwise short. In the air the owner cannot be pushed or pulled. "
              "Not possible while rooted or stunned.",
      .params =
          {
              {"distance", metres(1, 15, "Largest distance covered.")},
              {"speed", base::make<ParamSpecNumber>({
                            .kind = ParamSpecTag::number,
                            .min = 10,
                            .max = 60,
                            .def = 25,
                            .unit = "m/s",
                            .doc = "Speed of the jump.",
                        })},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            if (!o->alive || disabled(o) || base::bitAnd(o->cc, CC_ROOT) != 0) return;
            const auto [gx, gy] = goal(rt, n, c, o);
            const double dx = gx - o->x;
            const double dy = gy - o->y;
            const double d = base::sqrt(dx * dx + dy * dy);
            if (d < 1e-6) return;
            const double distance = n->p["distance"].asNumber();
            const double reach = base::min(d, distance);
            const auto [lx, ly] = landingPoint(rt, o, o->x + (dx / d) * reach, o->y + (dy / d) * reach, distance - reach);
            const double jx = lx - o->x;
            const double jy = ly - o->y;
            const double jd = base::sqrt(jx * jx + jy * jy);
            if (jd < 1e-6) return;
            displace(rt, o, jx / jd, jy / jd, jd, n->p["speed"].asNumber(), DISP_LEAP, 0, true);
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) -> double {
        const double quick = speedFactor(n->p["speed"].asNumber(), pr->k("dashSlowShare"));
        return pr->k("mobilityPerMetre") * n->p["distance"].asNumber() * pr->k("leapFactor") * quick;
      },
      .aim = AimKind::point,
      .groundMobility = true,
  });
  return value;
}

base::Ref<BlockSpec> mobHaste() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "mob.haste",
      .axis = "mob",
      .tier = 1,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Temporary movement speed for the unit it lands on (the owner without a delivery).",
      .note = "Several hastes do not add up: the strongest one applies. A slow multiplies with it.",
      .helpful = true,
      .params =
          {
              {"pct", base::make<ParamSpecNumber>({
                          .kind = ParamSpecTag::number,
                          .min = 0.05,
                          .max = 1,
                          .unit = "share",
                          .doc = "Share of movement speed added.",
                      })},
              {"seconds", seconds(0.5, 30, "Duration.", 3)},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::haste,
                      base::make<StatusOptions>({.value = n->p["pct"].asNumber(), .ticks = holdTicks(rt, c, n->p["seconds"].asNumber())}));
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) -> double {
        const double pct = n->p["pct"].asNumber();
        if (pr->holding) {
          pr->standing("moveSpeedPct", pct);
          return 0;
        }
        const double secs = n->p["seconds"].asNumber();
        const double flat = pr->k("hastePerSecond") * pct * secs;
        // High-uptime timed haste approaches the standing mobility Augment price (scaled with EHP), preventing
        // low-cooldown hastes from undercutting mobility Augments by an order of magnitude (run-07 h7-15).
        const double up = buffUptime(pr, secs, env);
        const double perUse = pr->sustained ? 1 : base::max(1e-9, pr->g);
        const double effW = base::max(1e-9, env->w > 0 ? env->w : env->fire);
        const double statVal = pr->statValue("moveSpeedPct", pct);
        const double timedMob = (statVal * up * pr->k("hasteUptimeShare") * base::max(1, effW) * env->units) / (perUse * effW);
        return base::max(flat, timedMob);
      },
      .sustainable = true,
  });
  return value;
}

base::Ref<BlockSpec> mobTeleport() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "mob.teleport",
      .axis = "mob",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::partial,
      .summary = "Relocates the owner to a fixed destination. Behind a channel this is the Uplink (v2 section 14).",
      .note = "Only the destination `base` (the owner's spawn point) exists. Missing: allied structures, Operatives and objects as destinations.",
      .params =
          {
              {"to", base::make<ParamSpecEnum>({
                         .kind = ParamSpecTag::enum_,
                         .values = {"base"},
                         .def = "base",
                         .doc = "Destination.",
                     })},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> /*n*/, base::Ref<FxCtx> /*c*/, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            if (!o->alive || disabled(o)) return;
            const auto player = rt->world->players[x->seat];
            const auto spawn = rt->ctx->bases[player->team]->spawns[player->slot];
            relocate(rt, o, spawn->x, spawn->y);
            // Arriving in the base ends a walk order as well.
            o->order = 0;
            o->targetId = 0;
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> /*n*/, base::Ref<PriceEnv> /*env*/) -> double { return pr->k("teleportBase"); },
  });
  return value;
}

}  // namespace cl::sim
