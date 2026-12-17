// Wave 7 Summon blocks: wld.turret, wld.pet, wld.clone.
// All summons use kind "drone" with isSummon = true (subtypes "turret", "pet", "clone") for full view/protocol compatibility.
#include "sim/programs/blocks/summons.h"

#include "sim/content/rules.h"
#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/exec.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/programs/zones.h"
#include "sim/systems/movement.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "sim/world/grid.h"

namespace cl::sim {

static std::tuple<double, double> clampPoint(base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, double range);
static base::Set<std::string> SUMMON_SPAWNERS();

static std::tuple<double, double> clampPoint(base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, double range) {
  auto [px, py] = aimPoint(n, c, range);
  const auto g = rt->ctx->grid;
  if (!isOpen(g, px, py)) {
    const double cell = nearestNavCell(g, px, py, c->x, c->y, 12, g->open);
    if (cell != -1) {
      const double cx = base::mod(cell, g->cols);
      px = (cx + 0.5) * g->cell;
      py = ((cell - cx) / g->cols + 0.5) * g->cell;
    }
  }
  return {px, py};
}

static base::Set<std::string> SUMMON_SPAWNERS() {
  static thread_local const base::Set<std::string> value = {"wld.decoy", "wld.clone", "wld.pet", "wld.turret", "vis.remote_view"};
  return value;
}

void checkNoSummonInDeath(base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string m)> err) {
  base::Fn<void(double)> visit;
  visit = [&](double idx) {
    const auto node = nodes[idx];
    if (SUMMON_SPAWNERS().has(node->block)) {
      err(base::cat(node->block, " cannot stand inside onDeath"));
      return;
    }
    for (const auto& slot : node->kids.keys()) {
      for (const auto& k : node->kids[slot]) visit(k);
    }
  };
  for (const auto& k : n->kids.get("onDeath").orElse(base::Array<double>{})) visit(k);
}

base::Ref<BlockSpec> wldTurret() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "wld.turret",
      .axis = "wld",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Deploys a stationary destructible gun turret that automatically fires at enemies in range.",
      .note = "Counterplay: walk outside `attackRange` or destroy the turret (`integrity`); capped at `maxActive` and expires after `seconds`.",
      .params =
          {
              {"range", metres(1, 12, "Placement range from the caster.", 6)},
              {"attackRange", metres(3, 12, "Attack range of the turret.", 7)},
              {"integrity", base::make<ParamSpecNumber>({
                                .kind = ParamSpecTag::number,
                                .min = 80,
                                .max = 2000,
                                .def = 260,
                                .unit = "Integrity",
                                .doc = "Integrity of the turret.",
                            })},
              {"amount", base::make<ParamSpecAmount>({
                             .kind = ParamSpecTag::amount,
                             .max = 500,
                             .def = 25,
                             .doc = "Damage dealt per turret shot (flat and scaling parts).",
                         })},
              {"aps", base::make<ParamSpecNumber>({
                          .kind = ParamSpecTag::number,
                          .min = 0.4,
                          .max = 2.5,
                          .def = 1,
                          .unit = "/s",
                          .doc = "Turret attacks per second.",
                      })},
              {"seconds", seconds(5, 60, "Lifetime of the turret.", 20)},
              {"maxActive", base::make<ParamSpecNumber>({
                                .kind = ParamSpecTag::number,
                                .min = 1,
                                .max = 3,
                                .def = 2,
                                .integer = true,
                                .unit = "turrets",
                                .doc = "Maximum active turrets from this Program.",
                            })},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            const double until = capUntil(rt, x, ticksOf(rt, n->p["seconds"].asNumber()));
            if (!o->alive || until <= rt->world->tick) return;
            if (!claimSingleSpawn(rt, x, n, c)) return;
            enforceSummonCap(rt, x->seat, x->prog->id, n->idx, n->p["maxActive"].asNumber());
            const auto [px, py] = clampPoint(rt, n, c, n->p["range"].asNumber());
            const double hz = rt->ctx->rules->tickRate;
            const auto t = addEntity(rt->world, EntityKind::drone, "turret", x->team, px, py);
            t->radius = 0.55;
            t->maxHp = n->p["integrity"].asNumber();
            t->hp = t->maxHp;
            t->speed = 0;
            t->baseSpeed = 0;
            t->lane = -1;
            t->isSummon = true;
            t->reward = 0;
            t->vision = base::max(6, (n->p["attackRange"].asNumber()) + 1);
            t->srcId = o->id;
            t->atkDamage = base::max(1, evalAmount(rt, x, c, base::fromJson<base::Ref<Amount>>(n->p["amount"]), 500));
            t->baseAtkDamage = t->atkDamage;
            t->atkType = DamageType::tech;
            t->atkRange = n->p["attackRange"].asNumber();
            t->baseAps = n->p["aps"].asNumber();
            t->atkCooldown = cooldownTicks(hz, n->p["aps"].asNumber());
            t->projSpeed = 24 / hz;
            const auto obj = base::make<SummonObject>({
                .type = ProgObjectTag::summon,
                .role = SummonObjectRole::turret,
                .exec = x,
                .node = n->idx,
                .c = childCtx(c),
                .until = until,
            });
            t->obj = ProgObject(obj);
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double dmg = pr->amount(base::fromJson<base::Ref<Amount>>(n->p["amount"]), n);
            const double aps = n->p["aps"].asNumber();
            const double secs = n->p["seconds"].asNumber();
            const double hp = n->p["integrity"].asNumber();
            const double maxActive = n->p["maxActive"].asNumber();
            const double atkRange = n->p["attackRange"].asNumber();
            const double placeRange = n->atCast ? 0.9 + 0.1 * reach(pr, n->p["range"].asNumber()) : 1;
            const double durCap = pr->k("fightSeconds") * 1.4;
            const double dur = secs <= durCap ? secs : durCap + (5 * (secs - durCap)) / (secs + durCap);
            const double survive = 0.45 + 1.15 * (hp / (hp + pr->k("summonIntegrityRef")));
            const double countScale = 1 + (maxActive - 1) * 0.6;
            pr->addUptime(PricerAddUptimeBucket::summon, base::min(secs, durCap) * countScale, env);
            const double combatDps = dmg * aps * dur * pr->k("turretFactor") * reach(pr, atkRange) * placeRange * survive;
            const double bodyVal = hp * pr->k("summonBodyFactor") * 0.85;
            const double laneVal = dmg * aps * secs * pr->k("summonLaneFactor");
            return (combatDps + bodyVal + laneVal) * countScale;
          },
      .aim = AimKind::point,
  });
  return value;
}

base::Ref<BlockSpec> wldPet() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "wld.pet",
      .axis = "wld",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Summons a mobile autonomous combat unit that follows the owner and attacks nearby enemies.",
      .note = "Counterplay: focus-fire or AoE the pet (`integrity`), kite outside its move speed, or outlast `seconds`; capped at `maxActive`.",
      .params =
          {
              {"integrity", base::make<ParamSpecNumber>({
                                .kind = ParamSpecTag::number,
                                .min = 100,
                                .max = 2500,
                                .def = 350,
                                .unit = "Integrity",
                                .doc = "Integrity of the pet.",
                            })},
              {"moveSpeed", base::make<ParamSpecNumber>({
                                .kind = ParamSpecTag::number,
                                .min = 3,
                                .max = 8,
                                .def = 5,
                                .unit = "m/s",
                                .doc = "Movement speed of the pet.",
                            })},
              {"attackRange", metres(1.2, 7, "Attack range of the pet.", 2)},
              {"amount", base::make<ParamSpecAmount>({
                             .kind = ParamSpecTag::amount,
                             .max = 500,
                             .def = 28,
                             .doc = "Damage per pet attack (flat and scaling parts).",
                         })},
              {"aps", base::make<ParamSpecNumber>({
                          .kind = ParamSpecTag::number,
                          .min = 0.4,
                          .max = 2.5,
                          .def = 1,
                          .unit = "/s",
                          .doc = "Pet attacks per second.",
                      })},
              {"seconds", seconds(5, 60, "Lifetime of the pet.", 20)},
              {"maxActive", base::make<ParamSpecNumber>({
                                .kind = ParamSpecTag::number,
                                .min = 1,
                                .max = 2,
                                .def = 1,
                                .integer = true,
                                .unit = "pets",
                                .doc = "Maximum active pets from this Program.",
                            })},
          },
      .slots = {},
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            const double until = capUntil(rt, x, ticksOf(rt, n->p["seconds"].asNumber()));
            if (!o->alive || until <= rt->world->tick) return;
            if (!claimSingleSpawn(rt, x, n, c)) return;
            enforceSummonCap(rt, x->seat, x->prog->id, n->idx, n->p["maxActive"].asNumber());
            const double hz = rt->ctx->rules->tickRate;
            const auto p = addEntity(rt->world, EntityKind::drone, "pet", x->team, o->x + c->dx * 1.1, o->y + c->dy * 1.1);
            p->radius = 0.45;
            p->maxHp = n->p["integrity"].asNumber();
            p->hp = p->maxHp;
            p->speed = (n->p["moveSpeed"].asNumber()) / hz;
            p->baseSpeed = p->speed;
            p->lane = -1;
            p->isSummon = true;
            p->reward = 0;
            p->vision = 7;
            p->srcId = o->id;
            p->atkDamage = base::max(1, evalAmount(rt, x, c, base::fromJson<base::Ref<Amount>>(n->p["amount"]), 500));
            p->baseAtkDamage = p->atkDamage;
            p->atkType = DamageType::kinetic;
            p->atkRange = n->p["attackRange"].asNumber();
            p->baseAps = n->p["aps"].asNumber();
            p->atkCooldown = cooldownTicks(hz, n->p["aps"].asNumber());
            p->projSpeed = p->atkRange > 2.5 ? 20 / hz : 0;
            const auto obj = base::make<SummonObject>({
                .type = ProgObjectTag::summon,
                .role = SummonObjectRole::pet,
                .exec = x,
                .node = n->idx,
                .c = childCtx(c),
                .until = until,
            });
            p->obj = ProgObject(obj);
            resolveWalls(rt->ctx->grid, p);
          },
      .value =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double dmg = pr->amount(base::fromJson<base::Ref<Amount>>(n->p["amount"]), n);
            const double aps = n->p["aps"].asNumber();
            const double secs = n->p["seconds"].asNumber();
            const double hp = n->p["integrity"].asNumber();
            const double spd = n->p["moveSpeed"].asNumber();
            const double maxActive = n->p["maxActive"].asNumber();
            const double durCap = pr->k("fightSeconds") * 1.5;
            const double dur = secs <= durCap ? secs : durCap + (5 * (secs - durCap)) / (secs + durCap);
            const double survive = 0.5 + 1.25 * (hp / (hp + pr->k("summonIntegrityRef")));
            const double mobility = 0.75 + 0.25 * (spd / 5);
            const double reachVal = 0.92 + 0.22 * reach(pr, n->p["attackRange"].asNumber());
            const double countScale = 1 + (maxActive - 1) * 0.65;
            pr->addUptime(PricerAddUptimeBucket::summon, base::min(secs, durCap) * countScale, env);
            const double combatDps = dmg * aps * dur * pr->k("petFactor") * reachVal * survive * mobility;
            const double bodyVal = hp * pr->k("summonBodyFactor");
            const double laneVal = dmg * aps * secs * pr->k("summonLaneFactor");
            return (combatDps + bodyVal + laneVal) * countScale;
          },
  });
  return value;
}

base::Ref<BlockSpec> wldClone() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "wld.clone",
      .axis = "wld",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary =
          "Creates a fighting illusion of the owner dealing `damageShare` of owner attack damage and taking `damageTakenMul` amplified damage.",
      .note = "Counterplay: takes amplified damage (`damageTakenMul`), deals reduced attack damage, expires after `seconds`, and can be identified "
              "by incoming damage taken.",
      .params =
          {
              {"damageShare", base::make<ParamSpecNumber>({
                                  .kind = ParamSpecTag::number,
                                  .min = 0.1,
                                  .max = 0.6,
                                  .def = 0.35,
                                  .unit = "share",
                                  .doc = "Share of the owner's basic-attack damage dealt by the clone.",
                              })},
              {"damageTakenMul", base::make<ParamSpecNumber>({
                                     .kind = ParamSpecTag::number,
                                     .min = 1.5,
                                     .max = 3,
                                     .def = 2,
                                     .unit = "x",
                                     .doc = "Damage multiplier taken by the clone (higher = more fragile).",
                                 })},
              {"integrity", base::make<ParamSpecNumber>({
                                .kind = ParamSpecTag::number,
                                .min = 150,
                                .max = 2000,
                                .def = 400,
                                .unit = "Integrity",
                                .doc = "Maximum Integrity of the clone.",
                            })},
              {"seconds", seconds(3, 20, "Lifetime of the clone.", 10)},
          },
      .slots = {{"onDeath", placeSlot("optional effect when the clone is destroyed or expires")}},
      .check = [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string)> err) { checkNoSummonInDeath(n, nodes, err); },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            if (!o->alive) return;
            if (!claimSingleSpawn(rt, x, n, c)) return;
            enforceSummonCap(rt, x->seat, x->prog->id, n->idx, 1);
            const auto cl_ = addEntity(rt->world, EntityKind::drone, "clone", x->team, o->x + c->dx * 1.1, o->y + c->dy * 1.1);
            cl_->radius = o->radius;
            cl_->maxHp = n->p["integrity"].asNumber();
            cl_->hp = cl_->maxHp;
            cl_->speed = o->speed;
            cl_->baseSpeed = o->baseSpeed;
            cl_->lane = -1;
            cl_->isSummon = true;
            cl_->reward = 0;
            cl_->vision = 7;
            cl_->srcId = o->id;
            cl_->atkDamage = base::max(1, o->atkDamage * (n->p["damageShare"].asNumber()));
            cl_->baseAtkDamage = cl_->atkDamage;
            cl_->atkType = o->atkType;
            cl_->atkRange = o->atkRange;
            cl_->baseAps = o->baseAps;
            cl_->atkCooldown = o->atkCooldown;
            cl_->projSpeed = o->projSpeed;
            const auto obj = base::make<SummonObject>({
                .type = ProgObjectTag::summon,
                .role = SummonObjectRole::clone,
                .exec = x,
                .node = n->idx,
                .c = childCtx(c),
                .until = capUntil(rt, x, ticksOf(rt, n->p["seconds"].asNumber())),
                .damageTakenMul = n->p["damageTakenMul"].asNumber(),
            });
            cl_->obj = ProgObject(obj);
            if (obj->until <= rt->world->tick) {
              cl_->alive = false;
              cl_->removed = true;
              return;
            }
            setupIllusion(rt->world, o, cl_, obj);
            resolveWalls(rt->ctx->grid, cl_);
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double share = n->p["damageShare"].asNumber();
            const double mul = n->p["damageTakenMul"].asNumber();
            const double secs = n->p["seconds"].asNumber();
            const double hp = n->p["integrity"].asNumber();
            const double effHp = hp / mul;
            const double durCap = pr->k("fightSeconds") * 1.3;
            const double dur = secs <= durCap ? secs : durCap + (4 * (secs - durCap)) / (secs + durCap);
            const double survive = 0.45 + 1.2 * (effHp / (effHp + pr->k("summonIntegrityRef")));
            const double dps = pr->stats->weaponPower * pr->stats->fireRate * share;
            pr->addUptime(PricerAddUptimeBucket::summon, base::min(secs, durCap), env);
            const double body = (pr->k("cloneBase") + effHp * pr->k("summonBodyFactor") * 0.8 + dps * dur * pr->k("petFactor") * survive +
                                 dps * secs * pr->k("summonLaneFactor") * 0.6) *
                                env->w;
            return body + pr->slot(n, "onDeath", scale(env, pr->k("decoyDeathShare")));
          },
  });
  return value;
}

}  // namespace cl::sim
