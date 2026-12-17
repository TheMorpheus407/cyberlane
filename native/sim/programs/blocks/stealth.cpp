// Wave 5 Stealth & Vision blocks: vis.stealth, vis.camouflage, vis.true_sight, wld.decoy, vis.disguise, vis.remote_view.
// All six enforce strict server-side fog filtering: hidden units produce zero information in enemy PlayerViews.
#include "sim/programs/blocks/stealth.h"

#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/blocks/summons.h"
#include "sim/programs/exec.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"
#include "sim/programs/zones.h"
#include "sim/systems/movement.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "sim/world/grid.h"

namespace cl::sim {

static std::tuple<double, double> clampAimPoint(base::Ref<CNode> n, base::Ref<FxCtx> c, double range);

static std::tuple<double, double> clampAimPoint(base::Ref<CNode> n, base::Ref<FxCtx> c, double range) {
  if (!n->atCast) return {c->x, c->y};
  const double dx = c->ax - c->x;
  const double dy = c->ay - c->y;
  const double d = base::sqrt(dx * dx + dy * dy);
  if (d <= range || d < 1e-6) return {c->ax, c->ay};
  return {c->x + (dx / d) * range, c->y + (dy / d) * range};
}

base::Ref<BlockSpec> visStealth() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "vis.stealth",
      .axis = "vis",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Makes the unit invisible to normal enemy vision for a duration.",
      .note = "Counterplay: breaks immediately on launching a basic attack or casting a Program; revealed by vis.true_sight, vis.reveal, wld.sensor, "
              "and enemy structures; still hit by untargeted skillshots and areas.",
      .helpful = true,
      .params =
          {
              {"seconds", seconds(0.5, 6, "Duration of full invisibility.", 2)},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::stealth, base::make<StatusOptions>({.value = 1, .ticks = ticksOf(rt, n->p["seconds"].asNumber())}));
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const auto secs = appliedSeconds(pr, n->p["seconds"].asNumber(), env);
            pr->addUptime(PricerAddUptimeBucket::stealth, secs, env);
            return pr->k("stealthBase") + pr->k("stealthPerSecond") * secs;
          },
  });
  return value;
}

base::Ref<BlockSpec> visCamouflage() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "vis.camouflage",
      .axis = "vis",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Hides the unit from enemy vision beyond `detectRadius` of enemy Operatives or structures.",
      .note = "Counterplay: breaks on attacking or casting; automatically spotted when within `detectRadius` of an enemy Operative or by enemy "
              "structures, vis.true_sight, wld.sensor, or vis.reveal.",
      .helpful = true,
      .params =
          {
              {"seconds", seconds(2, 30, "Duration of camouflage.", 8)},
              {"detectRadius", metres(3, 10, "Distance within which enemy Operatives detect the camouflaged unit.", 6)},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::camouflage,
                      base::make<StatusOptions>({.value = n->p["detectRadius"].asNumber(), .ticks = holdTicks(rt, c, n->p["seconds"].asNumber())}));
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const auto det = n->p["detectRadius"].asNumber();
            const auto hideFactor = 6 / det;
            if (pr->sustained) return pr->k("camouflageSustained") * hideFactor;
            return (pr->k("camouflageBase") + pr->k("camouflagePerSecond") * appliedSeconds(pr, n->p["seconds"].asNumber(), env)) * hideFactor;
          },
      .sustainable = true,
  });
  return value;
}

base::Ref<BlockSpec> visTrueSight() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "vis.true_sight",
      .axis = "vis",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Grants true sight within `radius` for a duration, revealing stealthed, camouflaged, cover-hidden units and hidden traps.",
      .note = "Finite-duration activations only (spec v3 section 6 excludes permanent cover-piercing body sight). Counterplay: disengage outside "
              "`radius` or wait out the buff.",
      .helpful = true,
      .params =
          {
              {"radius", metres(4, 20, "True-sight detection radius around the unit.", 10)},
              {"seconds", seconds(1, 20, "Duration of true sight.", 5)},
          },
      .slots = {},
      .checkProgram =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string)> err) {
            double maxSecs = n->p["seconds"].asNumber();
            const auto secScale = n->scales ? n->scales->get("seconds") : base::Opt<base::Record<double, BodyScaleKey>>{};
            if (secScale) {
              for (const auto& sk : secScale->keys()) {
                const auto c = secScale->get(sk);
                if (c.has() && *c > 0) maxSecs += *c * BODY_SCALE_MAP()[sk]->maxBuild;
              }
              maxSecs = base::min(20, maxSecs * 1, n->p["seconds"].asNumber() * 1.75);
            }
            double cur = n->parent;
            std::string slot = n->slot;
            double repeatMul = 1;
            double minDelayInterval = base::Infinity;
            while (cur >= 0) {
              const auto parent = nodes[cur];
              if ((parent->block == "act.passive" && base::startsWith(slot, "standing")) ||
                  (parent->block == "act.toggle" && base::startsWith(slot, "while"))) {
                err("vis.true_sight cannot stand inside a standing passive or toggle (permanent cover-piercing body sight is excluded)");
                return;
              }
              if (parent->block == "del.delay") {
                const auto rep = parent->p.get("repeat").orElse(1).asNumber();
                const auto iv = parent->p.get("seconds").orElse(1).asNumber();
                if (rep > 1) {
                  repeatMul *= rep;
                  if (iv < minDelayInterval) minDelayInterval = iv;
                }
              }
              if (parent->block == "trg.periodic") {
                const auto period = parent->p["seconds"].asNumber();
                const auto totalWindow = repeatMul > 1 ? base::max(maxSecs, (repeatMul - 1) * minDelayInterval + maxSecs) : maxSecs;
                if (totalWindow >= period * 0.5) {
                  err("vis.true_sight cannot sustain overlapping or near-permanent cover-piercing sight via trg.periodic (capped at < 50% of "
                      "period)");
                  return;
                }
              }
              slot = parent->slot;
              cur = parent->parent;
            }
            // Also reject single-Program rch.time actives whose duration meets or exceeds their recharge window.
            const auto root = nodes[0];
            if (root->block == "act.active" || root->block == "act.channel") {
              const auto chIdx = root->kids.get("charges").orElse(base::Array<double>{}).get(0);
              if (chIdx.has()) {
                const auto srcIdxs = nodes[*chIdx]->kids.get("sources").orElse(base::Array<double>{});
                for (const auto& si : srcIdxs) {
                  if (nodes[si]->block == "rch.time") {
                    const auto cd = nodes[si]->p["seconds"].asNumber();
                    const auto span = repeatMul > 1 ? base::max(maxSecs, (repeatMul - 1) * minDelayInterval + maxSecs) : maxSecs;
                    if (span >= cd) {
                      err("vis.true_sight duration cannot reach or exceed its own rch.time recharge (permanent cover-piercing body sight is "
                          "excluded)");
                      return;
                    }
                  }
                }
              }
            }
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || !controllable(*t)) return;
            addStatus(rt, x, n, *t, StatusKind::true_sight,
                      base::make<StatusOptions>({.value = n->p["radius"].asNumber(), .ticks = ticksOf(rt, n->p["seconds"].asNumber())}));
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const auto scaleR = n->p["radius"].asNumber() / 10;
            return pr->k("trueSightPerSecond") * scaleR * appliedSeconds(pr, n->p["seconds"].asNumber(), env);
          },
  });
  return value;
}

base::Ref<BlockSpec> wldDecoy() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "wld.decoy",
      .axis = "wld",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary =
          "Spawns a walking holographic decoy of the owner that advances along the aim and optionally triggers `onDeath` when shattered or expired.",
      .note = "Counterplay: deals no basic-attack damage, takes full damage, expires after `seconds`, and can be cleared with basic attacks or AoE.",
      .params =
          {
              {"distance", metres(2, 16, "Distance the decoy walks in the aimed direction.", 8)},
              {"seconds", seconds(1, 10, "Lifetime of the decoy.", 4)},
              {"integrity", base::make<ParamSpecNumber>(
                                {.min = 50, .max = 1500, .def = 200, .unit = "Integrity", .doc = "Integrity of the decoy before it shatters."})},
          },
      .slots =
          {
              {"onDeath", placeSlot("optional effect when the decoy is destroyed or expires")},
          },
      .check = [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string)> err) { checkNoSummonInDeath(n, nodes, err); },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            if (!o->alive || !claimSingleSpawn(rt, x, n, c)) return;
            enforceSummonCap(rt, x->seat, x->prog->id, n->idx, 2);
            const auto d = addEntity(rt->world, EntityKind::drone, "decoy", x->team, o->x, o->y);
            d->radius = o->radius;
            d->maxHp = n->p["integrity"].asNumber();
            d->hp = d->maxHp;
            d->speed = o->speed;
            d->baseSpeed = o->baseSpeed;
            d->lane = -1;
            d->isSummon = true;
            d->reward = 0;
            d->vision = 4;
            d->srcId = o->id;
            d->atkDamage = 0;
            d->facingX = c->dx;
            d->facingY = c->dy;
            const auto obj = base::make<SummonObject>({
                .type = ProgObjectTag::summon,
                .role = SummonObjectRole::decoy,
                .exec = x,
                .node = n->idx,
                .c = childCtx(c),
                .until = capUntil(rt, x, ticksOf(rt, n->p["seconds"].asNumber())),
            });
            d->obj = ProgObject(obj);
            if (obj->until <= rt->world->tick) {
              d->alive = false;
              d->removed = true;
              return;
            }
            setupIllusion(rt->world, o, d, obj);
            const auto g = rt->ctx->grid;
            const auto dist = n->p["distance"].asNumber();
            const auto tx = base::max(0.5, base::min(g->width - 0.5, o->x + c->dx * dist));
            const auto ty = base::max(0.5, base::min(g->height - 0.5, o->y + c->dy * dist));
            steerTo(d, tx, ty);
            resolveWalls(g, d);
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const auto secs = n->p["seconds"].asNumber();
            const auto hp = n->p["integrity"].asNumber();
            const auto hpFactor = 0.5 + 1.5 * (hp / (hp + 200));
            const auto distFactor = 0.8 + 0.2 * (n->p["distance"].asNumber() / 8);
            const auto body = (pr->k("decoyBase") + pr->k("decoyPerSecond") * secs) * hpFactor * distFactor * env->w;
            const auto death = pr->slot(n, "onDeath", scale(env, pr->k("decoyDeathShare")));
            return body + death;
          },
      .aim = AimKind::point,
  });
  return value;
}

base::Ref<BlockSpec> visDisguise() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "vis.disguise",
      .axis = "vis",
      .tier = 2,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Disguises the Operative to enemies as an allied Drone of the chosen type until it attacks, casts, or takes damage.",
      .note = "Counterplay: breaks immediately on taking any Integrity damage, attacking, or casting; `vis.reveal` pierces the disguise; allies "
              "always see the true Operative.",
      .helpful = true,
      .params =
          {
              {"as",
               base::make<ParamSpecEnum>({.values = {"melee", "ranged", "siege"}, .def = "melee", .doc = "Drone appearance shown to enemies."})},
              {"seconds", seconds(2, 30, "Duration of the disguise.", 10)},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto t = liveUnit(rt, c->targetId);
            if (!t || (*t)->kind != EntityKind::operative) return;
            addStatus(rt, x, n, *t, StatusKind::disguise,
                      base::make<StatusOptions>({.value = 1, .ticks = ticksOf(rt, n->p["seconds"].asNumber()), .stat = n->p["as"].asString()}));
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            return pr->k("disguiseBase") + pr->k("disguisePerSecond") * appliedSeconds(pr, n->p["seconds"].asNumber(), env);
          },
  });
  return value;
}

base::Ref<BlockSpec> visRemoteView() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "vis.remote_view",
      .axis = "vis",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Deploys a stationary destructible vision eye at the target point for a duration.",
      .note = "Counterplay: visible to enemies in their vision (never hidden by cover), destructible by basic attacks (`integrity`), finite "
              "lifetime, and capped at `maxActive`. Grants normal vision (not true sight).",
      .params =
          {
              {"range", metres(2, 35, "Placement range from the caster.", 12)},
              {"vision", metres(4, 18, "Vision radius of the remote eye.", 10)},
              {"seconds", seconds(4, 60, "Lifetime of the remote eye.", 20)},
              {"integrity",
               base::make<ParamSpecNumber>(
                   {.min = 50, .max = 500, .def = 120, .unit = "Integrity", .doc = "Integrity of the remote eye before enemies destroy it."})},
              {"maxActive",
               base::make<ParamSpecNumber>(
                   {.min = 1, .max = 4, .def = 2, .integer = true, .unit = "eyes", .doc = "Maximum active eyes from this Program at once."})},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            auto [px, py] = clampAimPoint(n, c, n->p["range"].asNumber());
            const auto g = rt->ctx->grid;
            if (!isOpen(g, px, py)) {
              const auto cell = nearestNavCell(g, px, py, c->x, c->y, 12, g->open);
              if (cell != -1) {
                const auto cx = base::mod(cell, g->cols);
                px = (cx + 0.5) * g->cell;
                py = ((cell - cx) / g->cols + 0.5) * g->cell;
              }
            }
            const auto maxActive = n->p["maxActive"].asNumber();
            const base::Array<base::Ref<Entity>> live;
            const base::Array<base::Ref<Entity>> seatWards;
            for (const auto& e : rt->world->entities) {
              if (e->kind == EntityKind::sensor && !e->removed && e->alive && e->obj && e->obj->is<WardObject>() &&
                  e->obj->as<WardObject>()->exec->seat == x->seat) {
                seatWards.push(e);
                if (e->obj->as<WardObject>()->exec->prog->id == x->prog->id && e->obj->as<WardObject>()->node == n->idx) live.push(e);
              }
            }
            while (live.length() >= maxActive) {
              const auto old = *live.shift();
              old->removed = true;
              old->alive = false;
              const auto idx = seatWards.indexOf(old);
              if (idx >= 0) seatWards.splice(idx, 1);
            }
            while (seatWards.length() >= 8) {
              const auto old = *seatWards.shift();
              old->removed = true;
              old->alive = false;
            }
            const auto e = addEntity(rt->world, EntityKind::sensor, "ward", x->team, px, py);
            e->radius = 0.35;
            e->maxHp = n->p["integrity"].asNumber();
            e->hp = e->maxHp;
            e->vision = n->p["vision"].asNumber();
            e->detects = false;
            e->srcId = o->id;
            const auto until = capUntil(rt, x, ticksOf(rt, n->p["seconds"].asNumber()));
            const auto ward = base::make<WardObject>({.type = ProgObjectTag::ward, .exec = x, .node = n->idx, .until = until});
            e->obj = ProgObject(ward);
            if (until <= rt->world->tick) {
              e->alive = false;
              e->removed = true;
            }
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> /*env*/) {
            const auto vision = n->p["vision"].asNumber();
            const auto secs = n->p["seconds"].asNumber();
            const auto maxActive = n->p["maxActive"].asNumber();
            const auto integrity = n->p["integrity"].asNumber();
            const auto range = base::min(n->p["range"].asNumber(), 24);
            const auto countScale = 1 + (maxActive - 1) * pr->k("sensorExtraShare");
            const auto survive = 0.6 + 0.4 * base::min(2, integrity / pr->k("sensorIntegrityRef"));
            return pr->k("remoteViewPerMetre") * vision * (secs / (secs + 12)) * countScale * reach(pr, range) * survive;
          },
      .aim = AimKind::point,
  });
  return value;
}

}  // namespace cl::sim
