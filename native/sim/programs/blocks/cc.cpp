// Crowd control and displacement (cc.*). Control lands on Operatives, Drones and neutrals; structures are immune.
// Besides its own value every control effect has a `lock`: how completely it keeps its target from dodging.
// The price function uses that to raise the value of dodgeable deliveries elsewhere in the build.
#include "sim/programs/blocks/cc.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/move.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

static double stunSeconds(base::Ref<CNode> n, double dist);

base::Ref<BlockSpec> ccSlow() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.slow",
      .axis = "cc",
      .tier = 1,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Movement speed reduction by a share, for a duration.",
      .note = "Several slows do not add up: the strongest one applies.",
      .hostile = true,
      .params =
          {
              {"pct", base::make<ParamSpecNumber>({.min = 0.05, .max = 0.9, .unit = "share", .doc = "Share of movement speed taken away."})},
              {"seconds", seconds(0.1, 10, "Duration.")},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(
                rt, x, n, *t, StatusKind::slow,
                base::make<StatusOptions>({.value = n->p["pct"].asNumber(), .ticks = ccTicks(*t, holdTicks(rt, c, n->p["seconds"].asNumber()))}));
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) -> double {
        if (pr->holding && env->self) {
          // A lasting slow on oneself is speed given up: it lowers the standing stats.
          pr->standing("moveSpeedPct", -n->p["pct"].asNumber());
          return 0;
        }
        return pr->k("slowPerSecond") * n->p["pct"].asNumber() * appliedSeconds(pr, n->p["seconds"].asNumber(), env);
      },
      .lock = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Opt<base::Ref<PriceEnv>> env) -> double {
        return pr->k("slowLock") * n->p["pct"].asNumber() * lockShare(pr, env, n->p["seconds"].asNumber());
      },
      .hold = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) -> double {
        return pr->k("slowHold") * n->p["pct"].asNumber() * appliedSeconds(pr, n->p["seconds"].asNumber(), env);
      },
      .sustainable = true,
  });
  return value;
}

static double stunSeconds(base::Ref<CNode> n, double dist) {
  return base::min(n->p["maxSeconds"].asNumber(), n->p["seconds"].asNumber() + n->p["perMetre"].asNumber() * dist);
}

base::Ref<BlockSpec> ccStun() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.stun",
      .axis = "cc",
      .tier = 1,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "No movement, no attacks, no casts. Interrupts wind-ups and channels.",
      .note =
          "`perMetre` lengthens the stun with the distance the delivering shot travelled, up to `maxSeconds` (the long-range arrow of the survey).",
      .hostile = true,
      .params =
          {
              {"seconds", seconds(0.1, 5, "Duration.")},
              {"perMetre",
               base::make<ParamSpecNumber>({.min = 0, .max = 0.5, .def = 0, .unit = "s/m", .doc = "Extra duration per metre the shot travelled."})},
              {"maxSeconds", seconds(0.1, 6, "Upper limit of the duration.", 5)},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(
                rt, x, n, *t, StatusKind::stun,
                base::make<StatusOptions>({.value = 1, .ticks = hardControlTicks(rt, x, n, *t, ccTicks(*t, ticksOf(rt, stunSeconds(n, c->dist))))}));
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) -> double {
        return pr->k("stunPerSecond") * appliedSeconds(pr, stunSeconds(n, pr->k("refTravel")), env);
      },
      .lock = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Opt<base::Ref<PriceEnv>> env) -> double {
        return lockShare(pr, env, stunSeconds(n, pr->k("refTravel")));
      },
      .hold = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) -> double {
        return appliedSeconds(pr, stunSeconds(n, pr->k("refTravel")), env);
      },
  });
  return value;
}

base::Ref<BlockSpec> ccRoot() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.root",
      .axis = "cc",
      .tier = 1,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "No movement; the unit may still attack and cast.",
      .note = "A rooted Operative cannot cast Programs that dash or leap at cast time; a blink still works.",
      .hostile = true,
      .params =
          {
              {"seconds", seconds(0.1, 6, "Duration.")},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::root,
                      base::make<StatusOptions>({.value = 1, .ticks = ccTicks(*t, ticksOf(rt, n->p["seconds"].asNumber()))}));
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) -> double {
        return pr->k("rootPerSecond") * appliedSeconds(pr, n->p["seconds"].asNumber(), env);
      },
      .lock = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Opt<base::Ref<PriceEnv>> env) -> double {
        return pr->k("rootLock") * lockShare(pr, env, n->p["seconds"].asNumber());
      },
      .hold = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) -> double {
        return pr->k("rootHold") * appliedSeconds(pr, n->p["seconds"].asNumber(), env);
      },
  });
  return value;
}

base::Ref<BlockSpec> ccAirborne() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.airborne",
      .axis = "cc",
      .tier = 1,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Knock-up: like a stun, as its own class so that later cleanses can be told to leave it alone.",
      .hostile = true,
      .params =
          {
              {"seconds", seconds(0.1, 2.5, "Duration.")},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::airborne,
                      base::make<StatusOptions>({.value = 1, .ticks = hardControlTicks(rt, x, n, *t, ticksOf(rt, n->p["seconds"].asNumber()))}));
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) -> double {
        return pr->k("airbornePerSecond") * appliedSeconds(pr, n->p["seconds"].asNumber(), env);
      },
      .lock = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Opt<base::Ref<PriceEnv>> env) -> double {
        return lockShare(pr, env, n->p["seconds"].asNumber());
      },
      .hold = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) -> double {
        return appliedSeconds(pr, n->p["seconds"].asNumber(), env);
      },
  });
  return value;
}

base::Ref<BlockSpec> ccSilence() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.silence",
      .axis = "cc",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "No Program casts for a duration. The unit still walks and attacks; its Daemons keep working.",
      .note = "A cast is refused with the reason `silenced`; a toggle that is on can still be switched off. A wind-up or channel already under way "
              "is not interrupted. Inside del.self it is a chosen drawback: the owner casts nothing else for the duration, and the price falls by "
              "what that keeps the build's other Programs from doing (nothing, if there are none).",
      .hostile = true,
      .params =
          {
              {"seconds", seconds(0.5, 15, "Duration.")},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::silence,
                      base::make<StatusOptions>({.value = 1, .ticks = ccTicks(*t, ticksOf(rt, n->p["seconds"].asNumber()))}));
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) -> double {
        return pr->k("silencePerSecond") * appliedSeconds(pr, n->p["seconds"].asNumber(), env);
      },
      .silences = [=](base::Ref<CNode> n) -> double { return n->p["seconds"].asNumber(); },
  });
  return value;
}

base::Ref<BlockSpec> ccKnockback() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.knockback",
      .axis = "cc",
      .tier = 1,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Pushes the unit away from where the delivery came from. It cannot act while it is being moved.",
      .note = "Walls stop the push. Interrupts wind-ups and channels. A unit in the middle of a leap is not pushed.",
      .hostile = true,
      .params =
          {
              {"distance", metres(0.5, 12, "Distance pushed.")},
              {"speed", base::make<ParamSpecNumber>({.min = 5, .max = 60, .def = 20, .unit = "m/s", .doc = "Speed of the push."})},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> /*x*/) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            const auto [ux, uy] = unitVector(c->sx, c->sy, t->x, t->y, c->dx, c->dy);
            push(rt, *t, ux, uy, n->p["distance"].asNumber(), n->p["speed"].asNumber());
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) -> double {
        const double d = n->p["distance"].asNumber();
        return pr->k("knockbackPerMetre") * d + (pr->k("stunPerSecond") * d) / n->p["speed"].asNumber();
      },
      .lock = [=](base::Ref<Pricer> pr, base::Ref<CNode> /*n*/, base::Opt<base::Ref<PriceEnv>> /*env*/) -> double { return pr->k("knockbackLock"); },
      .hold = [=](base::Ref<Pricer> /*pr*/, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) -> double {
        return n->p["distance"].asNumber() / n->p["speed"].asNumber();
      },
  });
  return value;
}

base::Ref<BlockSpec> ccPull() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cc.pull",
      .axis = "cc",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Pulls the unit toward the owner or toward where the delivery came from (a hook, a vortex).",
      .note = "Stops `gap` metres in front of the destination and at walls. The unit cannot act while it is being moved.",
      .hostile = true,
      .params =
          {
              {"to", base::make<ParamSpecEnum>({.values = {"caster", "origin"},
                                                .def = "caster",
                                                .doc = "Pull toward the owner's position now, or toward the place the delivery came from."})},
              {"distance", metres(0.5, 30, "Largest distance pulled.")},
              {"gap", metres(0, 5, "Distance from the destination at which the pull ends.", 1)},
              {"speed", base::make<ParamSpecNumber>({.min = 5, .max = 80, .def = 30, .unit = "m/s", .doc = "Speed of the pull."})},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            const auto o = ownerOf(rt, x);
            const double tx = n->p["to"].asString() == "caster" ? o->x : c->sx;
            const double ty = n->p["to"].asString() == "caster" ? o->y : c->sy;
            const double dx = tx - t->x;
            const double dy = ty - t->y;
            const double d = base::sqrt(dx * dx + dy * dy);
            const double move = base::min(n->p["distance"].asNumber(), d - n->p["gap"].asNumber());
            if (move <= 0 || d < 1e-6) return;
            push(rt, *t, dx / d, dy / d, move, n->p["speed"].asNumber());
          },
      .value = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) -> double {
        const double d = base::max(0.5, base::min(n->p["distance"].asNumber(), pr->k("refRange")) - 0.5 * n->p["gap"].asNumber());
        return pr->k("pullPerMetre") * d + (pr->k("stunPerSecond") * d) / n->p["speed"].asNumber();
      },
      .lock = [=](base::Ref<Pricer> pr, base::Ref<CNode> /*n*/, base::Opt<base::Ref<PriceEnv>> /*env*/) -> double { return pr->k("pullLock"); },
      .hold = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) -> double {
        const double d = base::max(0.5, base::min(n->p["distance"].asNumber(), pr->k("refRange")) - 0.5 * n->p["gap"].asNumber());
        return d / n->p["speed"].asNumber();
      },
  });
  return value;
}

}  // namespace cl::sim
