// Delivery blocks (del.*): targeted, self, line skillshot, empowered attack, delay timer, and global.
// Area deliveries (line_area, cone, circle, nova) live in delArea.ts.
#include "sim/programs/blocks/del.h"
#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/projectiles.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"

namespace cl::sim {

static double hitUnits(base::Ref<Pricer> /*pr*/, base::Ref<CNode> /*line*/);
static double falloffHits(double count, double falloff);

base::Ref<BlockSpec> delSelf() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "del.self",
      .axis = "del",
      .tier = 1,
      .category = Category::delivery,
      .status = BlockStatus::done,
      .summary = "Affects the owner. Helpful effects need no delivery to land on the owner; this block is for chosen drawbacks.",
      .note = "Inside del.self a hostile effect lands on the owner (a self-slow, for example) and lowers the price.",
      .params = {},
      .slots =
          {
              {"effects", unitSlot("what happens to the owner", true)},
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const base::Ref<Entity> o = ownerOf(rt, x);
            if (!o->alive) {
              return;
            }
            const auto k = hitCtx(c, o);
            k->self = true;
            run(rt, x, n, "effects", k);
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double baseW = env->w > 0 ? env->w : env->fire;
            const double baseWFull = env->wFull > 0 ? env->wFull : env->fire;
            const double baseN = env->n > 0 ? env->n : env->fire;
            const auto e = base::make<PriceEnv>(*env);
            e->w = baseW;
            e->wFull = baseWFull;
            e->n = baseN;
            e->self = true;
            e->pve = 0;
            e->siege = 0;
            return pr->slot(n, "effects", e);
          },
      .sustainable = true,
  });
  return value;
}

base::Ref<BlockSpec> delTargetEnemy() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "del.target_enemy",
      .axis = "del",
      .tier = 1,
      .category = Category::delivery,
      .status = BlockStatus::done,
      .summary = "Unit-targeted on an enemy. Cannot be dodged by walking once the cast resolves.",
      .note = "Range is checked when the command is applied, centre to edge. With a wind-up the target only has to be alive at the end. A speed "
              "above 0 sends a homing shot that is lost only if its target dies.",
      .params =
          {
              {"range", metres(1, 30, "Cast range, from the owner's centre to the target's edge.")},
              {"speed", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                     .min = 0,
                                                     .max = 80,
                                                     .def = 0,
                                                     .unit = "m/s",
                                                     .doc = "0 = the effect lands at once; above 0 a homing shot carries it."})},
              {"side", ENEMY_ONLY()},
              {"affects", AFFECTS()},
          },
      .slots =
          {
              {"effects", unitSlot("what happens to the target", true)},
          },
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            const double speed = n->p["speed"].asNumber();
            if (speed > 0 && speed < 5) err("\"speed\" must be 0 (instant) or at least 5 m/s");
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const base::Opt<base::Ref<Entity>> t = liveUnit(rt, c->aimId);
            if (!t || !accepts(x, n, *t)) {
              return;
            }
            if (n->p["speed"].asNumber() > 0)
              spawnHoming(rt, x, n, c, *t, n->p["speed"].asNumber());
            else {
              run(rt, x, n, "effects", hitCtx(c, *t));
            }
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double windup = 1 / (1 + pr->k("targetedWindup") * env->cast);
            const double speedMul = homingSpeedMul(pr, n->p["speed"].asNumber());
            const auto e = deliver(pr, n, env, reach(pr, n->p["range"].asNumber()) * windup * speedMul * pr->k("targetedPremium"), 1, 1, 1,
                                   n->p["range"].asNumber());
            e->pve /= base::max(1, pr->k("targetedPremium"));
            return pr->slot(n, "effects", e);
          },
      .aim = AimKind::enemy,
  });
  return value;
}

base::Ref<BlockSpec> delTargetAlly() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "del.target_ally",
      .axis = "del",
      .tier = 1,
      .category = Category::delivery,
      .status = BlockStatus::done,
      .summary = "Unit-targeted on an ally; the owner counts as an ally unless `includeSelf` is off.",
      .note = "A cast without a target lands on the owner if `includeSelf` is on.",
      .params =
          {
              {"range", metres(1, 30, "Cast range, centre to edge.")},
              {"includeSelf", base::make<ParamSpecBool>({.kind = ParamSpecTag::bool_, .def = true, .doc = "The owner may be the target."})},
              {"side", ALLY_ONLY()},
              {"affects", base::make<ParamSpecSet>({.kind = ParamSpecTag::set,
                                                    .values = {"operative", "drone"},
                                                    .def = base::Array<std::string>{"operative"},
                                                    .doc = "Allied unit classes that can be targeted."})},
          },
      .slots =
          {
              {"effects", unitSlot("what happens to the ally", true)},
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->aimId);
            if (!t || !accepts(x, n, *t)) return;
            if (t->id == x->ownerId && !n->p["includeSelf"].truthy()) return;
            run(rt, x, n, "effects", hitCtx(c, *t));
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double f = 1 + pr->k("allyDelivery") * reach(pr, n->p["range"].asNumber());
            return pr->slot(n, "effects", deliver(pr, n, env, f, 1, 1, 1, n->p["range"].asNumber()));
          },
      .aim = AimKind::ally,
  });
  return value;
}

/**
 * Share of a travelling shot's range inside which a target cannot leave its path:
 * d_safe = shotSpeed * ((halfWidth + radius) / targetSpeed + reaction - windUp), clamped to the range.
 */
double lineSafeDistance(base::Ref<Pricer> pr, double speed, double width, double windUp, double range) {
  const double stepOut = (width / 2 + pr->k("refTargetRadius")) / pr->k("refTargetSpeed");
  const double d = speed * (stepOut + pr->reaction - windUp);
  return base::max(0, base::min(range, d));
}

static double hitUnits(base::Ref<Pricer> /*pr*/, base::Ref<CNode> /*line*/) {
  // Invariant (Target classes): adding or changing target classes in `affects` never lowers an effect's price.
  return 1;
}

/** A fractional hit capacity weights the last hit by its share of the wave. */
static double falloffHits(double count, double falloff) {
  const double whole = base::floor(count);
  double total = 0;
  double hit = 1;
  for (double i = 0; i < whole; i++) {
    total += hit;
    hit *= falloff;
  }
  return total + (count - whole) * hit;
}

base::Ref<BlockSpec> delLine() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "del.line",
      .axis = "del",
      .tier = 1,
      .category = Category::delivery,
      .status = BlockStatus::done,
      .summary = "Line skillshot: a travelling shot with width, speed and range. The base delivery; everything else costs extra.",
      .note = "Walls stop it. Without a hit rule it stops at the first unit it affects. A range up to 300 m covers map-wide shots; in the fog a shot "
              "is seen only once it enters the other team's vision.",
      .params =
          {
              {"range", metres(1, 300, "Distance the shot travels.")},
              {"width", metres(0.2, 6, "Width of the shot.")},
              {"speed", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number, .min = 5, .max = 80, .unit = "m/s", .doc = "Speed of the shot."})},
              {"side", SIDE()},
              {"affects", AFFECTS()},
          },
      .slots =
          {
              {"hit", base::make<SlotSpec>({.accepts = base::Array<Category>{Category::hit},
                                            .many = false,
                                            .target = SlotSpecTarget::none,
                                            .doc = "hit.first (default), hit.pierce, hit.return, hit.bounce or hit.stick"})},
              {"onHit", unitSlot("what happens to each unit hit")},
              {"onEnd", placeSlot("what happens where the shot ends (at its range, at a wall, or at the unit that stopped it)")},
          },
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string)> err) {
            if (n->kids["onHit"].length() + n->kids["onEnd"].length() == 0) err("a shot needs something in onHit or onEnd");
            if (n->kids["hit"].length() > 0 && nodes[n->kids["hit"][0]]->block == "hit.stick" && n->kids["onEnd"].length() == 0) {
              err("hit.stick needs an onEnd payload on its del.line");
            }
          },
      .multiplicity = [=](base::Ref<CNode> n, std::string slot, base::Array<base::Ref<CNode>> nodes) -> double {
        if (slot != "onHit") return 1;
        const base::Null<base::Ref<CNode>> hit = n->kids["hit"].length() > 0 ? base::Null<base::Ref<CNode>>(nodes[n->kids["hit"][0]]) : base::none;
        if (hit == base::none || hit->block == "hit.first" || hit->block == "hit.stick") return 1;
        if (hit->block == "hit.bounce") return 1 + hit->p["bounces"].asNumber();
        return hit->p["max"].asNumber() * (hit->block == "hit.return" ? 2 : 1);
      },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const base::Null<base::Ref<CNode>> rawHit =
                n->kids["hit"].length() > 0 ? base::Null<base::Ref<CNode>>(x->prog->nodes[n->kids["hit"][0]]) : base::none;
            const auto hit = rawHit != base::none && rawHit->scales
                                 ? base::Null<base::Ref<CNode>>(resolveScaledNodeForEntity(*rawHit, ownerOf(rt, x), rt->ctx->rules->tickRate))
                                 : rawHit;
            const auto rule = hit == base::none ? "hit.first" : hit->block;
            const auto p = hit == base::none ? base::Record<base::Json>{} : hit->p;
            const auto options = base::make<ShotOptions>({
                .speed = n->p["speed"].asNumber(),
                .range = n->p["range"].asNumber(),
                .width = n->p["width"].asNumber(),
                .maxHits = rule == "hit.first" || rule == "hit.stick" ? 1
                           : rule == "hit.bounce"                     ? 1 + p["bounces"].asNumber()
                                                                      : p["max"].asNumber(),
                .falloff = rule == "hit.pierce" || rule == "hit.bounce" ? p["falloff"].asNumber() : 1,
                .returns = rule == "hit.return",
                .backHits = rule == "hit.return" ? p["max"].asNumber() : 0,
                .backMul = rule == "hit.return" ? p["factor"].asNumber() : 1,
            });
            if (rule == "hit.bounce") {
              options->bounces = p["bounces"].asNumber();
              options->bounceRange = p["bounceRange"].asNumber();
            }
            if (rule == "hit.stick" && hit != base::none) {
              options->stickDelay = p["delay"].asNumber();
              options->stickNode = hit->idx;
            }
            spawnShot(rt, x, n, c, options);
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double range = n->p["range"].asNumber();
            const double safeRange = lineSafeDistance(pr, n->p["speed"].asNumber(), n->p["width"].asNumber(), env->cast, range);
            const double safe = safeRange / range;
            double units = hitUnits(pr, n);
            double drones = 1;
            bool through = false;
            bool bounceWave = false;
            double stickFactor = 1;
            if (n->kids["hit"].length() > 0) {
              const auto hit = pr->node(n->kids["hit"][0]);
              if (hit->spec->value) units = (*hit->spec->value)(pr, hit, env);
              if (hit->block == "hit.pierce" || hit->block == "hit.return") {
                // Wider piercing shots sweep more of a marching wave, with geometric falloff on each hit.
                const double widthCap = base::min(pr->k("maxDrones"), pr->k("lineDrones") * base::max(0.5, 0.34 + 0.42 * n->p["width"].asNumber()));
                const double count = base::min(hit->p["max"].asNumber(), widthCap);
                const double f = hit->block == "hit.pierce" ? hit->p["falloff"].asNumber() : 1;
                drones = falloffHits(count, f);
                if (hit->block == "hit.return") drones *= 1 + hit->p["factor"].asNumber();
                through = true;
              } else if (hit->block == "hit.bounce") {
                const double count = base::min(1 + hit->p["bounces"].asNumber(), pr->k("maxDrones"));
                const double f = hit->p["falloff"].asNumber();
                drones = falloffHits(count, f);
                bounceWave = true;
              } else if (hit->block == "hit.stick") {
                stickFactor = pr->k("stickAttachBonus") / (1 + hit->p["delay"].asNumber() * pr->k("stickFuseDiscount"));
              }
            }
            const double widthMul = 1 + pr->k("lineWidthBonus") * n->p["width"].asNumber();
            const double spd = n->p["speed"].asNumber();
            const double speedMul = 1 + pr->k("lineSpeedBonus") * (spd / (spd + 20) - 0.35);
            // Wide/fast zero-windup line shots with large undodgeable distance (`safeRange` >= refRange) behave like
            // targeted deliveries against even a perfect dodge script while staying strictly monotonic in range.
            const double safeFrac = base::min(1, safeRange / base::max(1, pr->k("refRange") * 1.15));
            const double instantPrem = n->p["side"].asString() == "ally" ? 1 : 1 + (pr->k("targetedPremium") - 1) * safeFrac * safeFrac * 0.65;
            const double rBase = reach(pr, base::min(range, pr->k("maxPricedRange"))) * widthMul * speedMul;
            const double r = rBase * instantPrem;
            const auto hitEnv = deliver(pr, n, env, r, safe, units, drones, range);
            // Keep wave pve tied to geometric reach (`rBase`) rather than Operative `instantPrem`, and weight multi-Drone
            // shots that bypass `areaDroneHits = 1` by full lane wave cadence (run-10 h10-13 / h4-17).
            if (hitEnv->pve > 0 && instantPrem > 1) hitEnv->pve /= base::min(r, 1.5) / base::min(rBase, 1.5);
            const double waveSpam = !pr->sustained && !pr->chargedTrigger ? 1 + base::max(0, pr->uses - 7) * 0.08 : 1;
            const double laneCadence = !pr->sustained && !pr->chargedTrigger && pr->g1 > 0 ? base::max(1, (pr->uses * 0.56) / pr->g1) * waveSpam : 1;
            if (through && pr->k("droneValue") > 0)
              hitEnv->pve *= (pr->k("pierceDroneValue") / pr->k("droneValue")) * laneCadence;
            else if (bounceWave)
              hitEnv->pve *= 2.0 * laneCadence;
            const double end = ((1 + dodgeWeight(pr, safe)) / 2) * stickFactor;
            const double baseWFull = env->wFull > 0 ? env->wFull : env->fire;
            auto endBase = env;
            if (!(env->w > 0)) {
              endBase = base::make<PriceEnv>(*env);
              endBase->w = env->fire;
              endBase->wFull = baseWFull;
              endBase->n = env->fire;
            }
            const auto endEnv = base::make<PriceEnv>(*scale(endBase, r * end));
            endEnv->wFull = baseWFull * r;
            endEnv->rel = env->rel * safe;
            endEnv->gate = safe < 1 && env->gate < 0 ? n->idx : env->gate;
            endEnv->pve = env->pve * base::min(r, 1.5);
            endEnv->siege = env->siege;
            endEnv->maxRange = base::min(env->maxRange, range);
            const double onHit = pr->slot(n, "onHit", hitEnv);
            return onHit + pr->slot(n, "onEnd", endEnv);
          },
      .aim = AimKind::point,
  });
  return value;
}

base::Ref<BlockSpec> delAttack() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "del.attack",
      .axis = "del",
      .tier = 1,
      .category = Category::delivery,
      .status = BlockStatus::done,
      .summary = "Empowers the next basic attacks: their effects ride on the attack and land with it.",
      .note = "The attack stays a basic attack: it homes, it triggers on-hit Daemons at full strength, and it needs a target in attack range. "
              "Attacks by the owner on its own Drones carry nothing.",
      .params =
          {
              {"count",
               base::make<ParamSpecNumber>(
                   {.kind = ParamSpecTag::number, .min = 1, .max = 5, .def = 1, .integer = true, .unit = "", .doc = "Attacks that are empowered."})},
              {"window", seconds(1, 15, "Time within which the attacks must be launched.", 5)},
              {"side", ENEMY_ONLY()},
              {"affects", base::make<ParamSpecSet>({.kind = ParamSpecTag::set,
                                                    .values = {"operative", "drone", "neutral", "structure"},
                                                    .def = base::Array<std::string>{"operative", "drone", "neutral", "structure"},
                                                    .doc = "Unit classes on which the empowered attack has its effect."})},
          },
      .slots =
          {
              {"onHit", unitSlot("what happens to the unit the attack lands on", true)},
          },
      .multiplicity = [=](base::Ref<CNode> n, std::string /*slot*/, base::Array<base::Ref<CNode>> /*nodes*/) -> double {
        return n->p["count"].asNumber();
      },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            if (!o->alive) return;
            addStatus(rt, x, n, o, StatusKind::empower,
                      base::make<StatusOptions>({.value = n->p["count"].asNumber(), .ticks = ticksOf(rt, n->p["window"].asNumber()), .c = c}));
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double count = n->p["count"].asNumber();
            const double landing = pr->k("attackOnOperatives") * pr->stats->fireRate * 60;
            const double wanted = base::max(1e-9, (pr->sustained ? 1 : pr->g) * count);
            const double share = softCap(wanted, landing) / wanted;
            const double win = n->p["window"].asNumber();
            const double winMul = 0.62 + 0.38 * (win / (win + 4));
            const double r = reach(pr, pr->stats->attackRange) * pr->k("empowerFactor") * count * share * winMul;
            const auto e = deliver(pr, n, env, r, 1, 1);
            e->n = env->n * count * share;
            e->pve = touchesWaves(n) ? env->pve * count * (1 - share) : 0;
            e->siege *= count;
            return pr->slot(n, "onHit", e);
          },
  });
  return value;
}

base::Ref<BlockSpec> delDelay() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "del.delay",
      .axis = "del",
      .tier = 1,
      .category = Category::delivery,
      .status = BlockStatus::done,
      .summary = "Timer: runs its children after a delay, and again on an interval for a finite number of repetitions.",
      .note = "The repetition count is fixed when the node runs: all repetitions are scheduled at once with the captured definition. `repeat` 0 runs "
              "nothing. The place and the aim are those of the moment the timer was set.",
      .params =
          {
              {"seconds", seconds(0.1, 10, "Delay before the first run.")},
              {"repeat", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                      .min = 0,
                                                      .max = 20,
                                                      .def = 1,
                                                      .integer = true,
                                                      .unit = "",
                                                      .doc = "How many times the children run."})},
              {"interval", seconds(0.1, 10, "Time between two runs.", 1)},
          },
      .slots =
          {
              {"then",
               base::make<SlotSpec>({.accepts = base::Array<Category>{Category::delivery, Category::action, Category::effect, Category::condition},
                                     .many = true,
                                     .required = true,
                                     .target = SlotSpecTarget::inherit,
                                     .doc = "what runs when the timer fires"})},
          },
      .multiplicity = [=](base::Ref<CNode> n, std::string /*slot*/, base::Array<base::Ref<CNode>> /*nodes*/) -> double {
        return n->p["repeat"].asNumber();
      },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const double repeat = n->p["repeat"].asNumber();
            for (double i = 0; i < repeat; i++) {
              run(rt, x, n, "then", c, ticksOf(rt, n->p["seconds"].asNumber() + i * n->p["interval"].asNumber()));
            }
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double repeat = n->p["repeat"].asNumber();
            const double secs = n->p["seconds"].asNumber();
            const double delayMul = 1 / (1 + pr->k("delayDiscount") * secs);
            const auto e = base::make<PriceEnv>(*scale(env, repeat * delayMul));
            e->cast = env->cast + secs;
            return pr->slot(n, "then", e);
          },
      .keepsAim = true,
  });
  return value;
}

base::Ref<BlockSpec> delGlobal() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "del.global",
      .axis = "del",
      .tier = 2,
      .category = Category::delivery,
      .status = BlockStatus::done,
      .summary = "Reaches every unit of the named classes on the map, wherever it is.",
      .note = "With `requiresVision` only units the owner's team sees at that moment are reached.",
      .params =
          {
              {"requiresVision",
               base::make<ParamSpecBool>({.kind = ParamSpecTag::bool_, .def = false, .doc = "Only units the owner's team currently sees."})},
              {"side", SIDE()},
              {"affects", base::make<ParamSpecSet>({.kind = ParamSpecTag::set,
                                                    .values = {"operative", "drone", "neutral", "structure"},
                                                    .def = base::Array<std::string>{"operative"},
                                                    .doc = "Unit classes reached."})},
          },
      .slots =
          {
              {"effects", unitSlot("what happens to each unit reached", true)},
          },
      .multiplicity = [=](base::Ref<CNode> /*n*/, std::string /*slot*/, base::Array<base::Ref<CNode>> /*nodes*/) -> double { return 16; },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto needVision = n->p["requiresVision"].asBool();
            const auto k = childCtx(c);
            k->targetId = 0;
            for (const auto& e : rt->world->entities) {
              if (!accepts(x, n, e)) continue;
              if (needVision && e->team != x->team && base::bitAnd(e->seenBy, base::shl(1, x->team)) == 0) continue;
              run(rt, x, n, "effects", hitCtx(k, e));
            }
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double windup = 1 / (1 + pr->k("targetedWindup") * env->cast);
            const double vision = n->p["requiresVision"].truthy() ? pr->k("globalNeedsVision") : 1;
            const auto e = deliver(pr, n, env, pr->k("globalReach") * windup * vision * pr->k("targetedPremium"), 1,
                                   base::min(pr->k("globalTargets"), pr->foes), pr->k("maxDrones") * 2);
            e->pve /= base::max(1, pr->k("targetedPremium"));
            return pr->slot(n, "effects", e);
          },
  });
  return value;
}

}  // namespace cl::sim
