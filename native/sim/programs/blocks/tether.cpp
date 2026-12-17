// Tether (cc.tether): links target to the caster or origin point; if not broken by distance within `seconds`, triggers `onHold`.
#include "sim/programs/blocks/tether.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"
#include "sim/world/entity.h"

namespace cl::sim {

base::Ref<BlockSpec> ccTether() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.tether",
      .axis = "cc",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Links the target to the caster or cast origin; if it fails to break `breakRange` before `seconds` elapses, `onHold` fires.",
      .note = "Checks tether distance every tick; walking or dashing outside `breakRange` (or killing the caster when anchored to `caster`) "
              "snaps the link harmlessly. Counterplay: sprint, dash or blink past `breakRange` before the timer completes, or cleanse the tether.",
      .hostile = true,
      .params =
          {
              {"to", base::make<ParamSpecEnum>({.kind = ParamSpecTag::enum_,
                                                .values = {"caster", "origin"},
                                                .def = "caster",
                                                .doc = "Anchor the link to the caster's live position or to where the hit originated."})},
              {"seconds", seconds(0.5, 5, "Time the tether must hold before `onHold` resolves.", 1.5)},
              {"breakRange", metres(2, 16, "Distance beyond which the tether snaps without firing `onHold`.", 6)},
          },
      .slots = {{"onHold", unitSlot("effects that resolve on the target if the tether holds for the full duration", true)}},
      .resolve =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            const double ticks = ticksOf(rt, n->p["seconds"].asNumber());
            addStatus(rt, x, n, *t, StatusKind::tether,
                      base::make<StatusOptions>({
                          .value = n->p["breakRange"].asNumber(),
                          .ticks = ticks,
                          .interval = 1,
                          .c = c,
                          .ax = c->sx,
                          .ay = c->sy,
                          .anchorId = x->ownerId,
                      }));
          },
      .price =
          [](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double secs = n->p["seconds"].asNumber();
            const double br = n->p["breakRange"].asNumber();
            // Escape chance scales with how quickly reference moveSpeed can cover half of breakRange.
            const double walkOut = br / base::max(1, pr->k("refTargetSpeed"));
            const double holdProb = base::max(0.2, base::min(0.95, walkOut / (walkOut + secs * pr->k("tetherEscapeSlope"))));
            const double followBonus = n->p["to"].asString() == "caster" ? 1.15 : 1;
            const double w = base::min(1, holdProb * followBonus);
            return pr->slot(n, "onHold", scale(env, w));
          },
      .pulse =
          [](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<Status> s, base::Ref<Entity> t) {
            double ax = s->ax.orElse(t->x);
            double ay = s->ay.orElse(t->y);
            if (n->p["to"].asString() == "caster") {
              const auto o = getEntity(rt->world, s->anchorId.orElse(s->exec->ownerId));
              if (!o || !o->alive || o->removed) {
                s->until = rt->world->tick;
                return;
              }
              ax = o->x;
              ay = o->y;
            }
            const double dx = t->x - ax;
            const double dy = t->y - ay;
            const double br = n->p["breakRange"].asNumber();
            if (dx * dx + dy * dy > br * br) {
              // Target escaped beyond breakRange: tether snaps without firing onHold.
              s->until = rt->world->tick;
              return;
            }
            if (rt->world->tick >= s->until) {
              const auto base_ = blankCtx(ax, ay);
              base_->dist = s->dist;
              base_->stacks = s->stacks;
              base_->mul = s->mul;
              run(rt, s->exec, n, "onHold", hitCtx(base_, t));
            }
          },
  });
  return value;
}

}  // namespace cl::sim
