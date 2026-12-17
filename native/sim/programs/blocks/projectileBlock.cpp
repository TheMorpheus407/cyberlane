// Projectile block (def.projectile_block): deploys a barrier field that destroys incoming enemy projectiles.
#include "sim/programs/blocks/projectileBlock.h"

#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/programs/zones.h"

namespace cl::sim {

base::Ref<BlockSpec> defProjectileBlock() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "def.projectile_block",
      .axis = "def",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Deploys a protective barrier that intercepts and destroys incoming enemy Program projectiles (shots and homing casts). "
                 "Basic attacks are targeted and pass it.",
      .note =
          "With `follow` on, moves with the owner; with `integrity` > 0, shatters once it absorbs that much projectile damage. "
          "Counterplay: basic attacks, instant ground areas (circle, nova, cone, line area) and flanking around the barrier bypass it completely.",
      .params =
          {
              {"range", metres(0, 12, "Placement range from the owner when not following.", 3)},
              {"radius", metres(1, 6, "Radius of the projectile-blocking field.", 2.5)},
              {"seconds", seconds(0.5, 8, "Duration.", 2.5)},
              {"integrity", base::make<ParamSpecNumber>({
                                .kind = ParamSpecTag::number,
                                .min = 0,
                                .max = 2000,
                                .def = 0,
                                .unit = "damage",
                                .doc = "0 = indestructible for the duration; above 0 = projectile damage absorbed before shattering.",
                            })},
              {"follow", base::make<ParamSpecBool>({
                             .kind = ParamSpecTag::bool_,
                             .def = false,
                             .doc = "Barrier moves centred on the owner.",
                         })},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            const bool follow = n->p["follow"].asBool();
            if (follow && !o->alive) return;
            if (!claimSingleSpawn(rt, x, n, c)) return;
            enforceZoneCap(rt, x->seat, x->prog->id, n->idx, 1);
            const auto k = childCtx(c);
            k->targetId = 0;
            if (follow) {
              k->x = o->x;
              k->y = o->y;
            } else if (n->atCast) {
              const double range = n->p["range"].asNumber();
              const double dx = c->ax - c->x;
              const double dy = c->ay - c->y;
              const double d = base::sqrt(dx * dx + dy * dy);
              if (d <= range || d < 1e-6) {
                k->x = c->ax;
                k->y = c->ay;
              } else {
                k->x = c->x + (dx / d) * range;
                k->y = c->y + (dy / d) * range;
              }
            }
            spawnZone(rt, x, n, k,
                      base::make<ZoneOptions>({
                          .mode = ZoneOptionsMode::barrier,
                          .radius = n->p["radius"].asNumber(),
                          .ticks = ticksOf(rt, n->p["seconds"].asNumber()),
                          .first = 0,
                          .interval = 0,
                          .followId = follow ? o->id : 0,
                          .revealRange = 0,
                          .hp = n->p["integrity"].asNumber(),
                      }));
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv>) {
            const double secs = n->p["seconds"].asNumber();
            const double radius = n->p["radius"].asNumber();
            const double hp = n->p["integrity"].asNumber();
            const bool follow = n->p["follow"].asBool();
            const double size = 0.6 + 0.4 * (radius / 2.5);
            // Indestructible (hp === 0) sits strictly above any finite damage cap.
            const double durFactor = hp > 0 ? 0.35 + 0.55 * (hp / (hp + pr->k("barrierIntegrityRef"))) : 1;
            const double placement = follow ? 1.2 : 0.85 + 0.15 * reach(pr, n->p["range"].asNumber());
            return pr->k("projectileBlockPerSecond") * secs * size * durFactor * placement;
          },
      .aim = AimKind::point,
  });
  return value;
}

}  // namespace cl::sim
