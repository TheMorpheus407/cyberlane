// Levels without a cap: bought stats and bought amounts go on for good at a price that keeps
// rising; where the simulation or a rule sets a limit the value saturates smoothly instead of the purchase being
// refused; and nothing below the old caps changes.
#include "base/test.h"
#include "sim/content/statLimits.h"
#include "sim/pricing/stats.h"
#include "sim/programs/registry.h"
#include "sim/programs/scaling.h"
#include "sim/programs/validate.h"
#include "sim/shop/index.h"
#include "sim/shop/offers.h"
#include "sim/systems/commands.h"
#include "sim/systems/hashState.h"
#include "sim/systems/transaction.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Null<base::Ref<CatalogueStep>> findFlatUp(base::Ref<Scene> s, base::Ref<BuildRequest> build);

static base::Ref<BuildRequest> EMPTY() {
  static thread_local const auto value = base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}});
  return value;
}

CL_TEST("uncapped: up to its reference level every stat is worth exactly what it was (full steps)") {
  const auto s = scene();
  const auto balance = loadBalance();
  for (const auto& id : balance->augments.keys()) {
    const auto a = balance->augments[id];
    for (const auto& level : base::Array<double>{1, base::ceil(a->maxLevel / 2), a->maxLevel}) {
      test::equal(augmentBonus(s->ctx->rules, a, level), level * a->perLevel, base::cat(id, " at level ", level));
    }
  }
}

CL_TEST("uncapped: the saturation curve is smooth at the knee, rising, and never reaches its limit") {
  test::equal(saturate(3, 5, 10), 3);
  test::equal(saturate(5, 5, 10), 5);
  test::ok(base::abs(saturate(5.001, 5, 10) - 5.001) < 1e-5, "slope 1 just beyond the knee");
  double prev = 5;
  for (const auto& x : base::Array<double>{6, 8, 12, 50, 1000, 1e9}) {
    const auto v = saturate(x, 5, 10);
    test::ok(v > prev && v < 10, base::cat("saturate(", x, ") = ", v));
    prev = v;
  }
  test::equal(saturate(7, 5, 5), 5, "a knee on the limit is a plain limit");
}

CL_TEST("uncapped: fire rate can be bought far past its old cap; every level costs Credits and the price keeps rising") {
  const auto s = scene();
  auto build = EMPTY();
  double price = 0;
  double lastCost = 0;
  for (double level = 1; level <= 120; level++) {
    const auto step = findStep(s->ctx->pricing, build, "stat:fireRate:up", DEFAULT_CATALOGUE());
    test::ok(step, base::cat("level ", level, " is offered"));
    test::ok(step->cost >= 1, base::cat("level ", level, " costs Credits (", step->cost, ")"));
    test::ok(step->price > price, base::cat("the build price rises at level ", level));
    price = step->price;
    lastCost = step->cost;
    build = step->build;
  }
  test::equal(build->augments["fireRate"], 120);
  test::ok(lastCost >= 1);
  const auto old = s->ctx->rules->augments["fireRate"]->maxLevel;
  test::ok(standingStats(s->ctx->rules, {{"fireRate", old + 10}})->fireRate > standingStats(s->ctx->rules, {{"fireRate", old}})->fireRate + 0.99,
           "ten levels past the old cap are ten full steps");
}

CL_TEST("uncapped: at the highest level the attack interval stays above one tick and the fight runs") {
  const auto s = scene();
  const base::Record<double> all{};
  for (const auto& id : s->ctx->rules->augmentIds) all.set(id, MAX_AUGMENT_LEVEL);
  equip(s, A, {}, all, true, 1e15);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  test::ok(a->atkCooldown >= 2, base::cat("attack interval ", a->atkCooldown, " ticks"));
  test::ok(a->baseSpeed * s->ctx->rules->tickRate < s->ctx->rules->tickRate / 2, "move speed stays below half a metre a tick");
  test::ok(base::abs(a->radius - 1.25) < 1e-6, "the body stays at the widest the map lets through");
  test::ok(a->critChance <= 1 && a->baseLifesteal <= 0.8 && a->kineticPen <= 0.6 && a->resilience <= 80);
  test::ok(a->vision <= s->ctx->visionReach, "vision stays inside the reach every sight check searches");
  for (const auto& v :
       base::Array<double>{a->maxHp, a->baseAtkDamage, a->atkRange, a->projSpeed, a->basePlating, a->baseCompute, a->bwMax, a->enMax}) {
    test::ok(base::isFinite(v) && v > 0);
  }
  const auto price = buildPrice(s->ctx, base::JsonObject{{"augments", base::toJson(all)}});
  test::ok(base::isSafeInteger(price) && price > 0, base::cat("the price stays a whole number (", price, ")"));
  place(s, a, 40, 20);
  place(s, b, 45, 20);
  b->maxHp = b->hp = 1e9;
  orderAttack(s, A, b);
  run(s, 90);
  test::ok(b->hp < 1e9 && base::isFinite(b->hp), "attacks land");
  test::ok(base::isFinite(a->hp) && a->hp > 0);
  test::equal(hashWorld(s->world), hashWorld(s->world), "the state still hashes");
  const auto over = commitBuild(s->ctx, s->world, A,
                                base::JsonObject{{"augments", base::JsonObject{{"weapon", MAX_AUGMENT_LEVEL + 1}}}, {"programs", base::JsonArray{}}});
  test::equal(over->reason, "aboveMaxLevel", "beyond the engineering limit of the wire a level is refused");
}

CL_TEST("uncapped: limited stats saturate towards their limit and keep rising level by level") {
  const auto s = scene();
  const auto rate = [&](double level) {
    return standingStats(s->ctx->rules, {{"fireRate", level}})->fireRate;
  };
  const auto limit = s->ctx->rules->tickRate / 2;
  double prev = rate(0);
  for (const auto& level : base::Array<double>{20, 70, 100, 200, 500, MAX_AUGMENT_LEVEL}) {
    const auto v = rate(level);
    test::ok(v > prev && v < limit, base::cat("fire rate at level ", level, ": ", v));
    prev = v;
  }
  const auto res = [&](double level) {
    return standingStats(s->ctx->rules, {{"resilience", level}})->resilience;
  };
  test::equal(res(10), 50);
  test::ok(res(11) > 50 && res(11) < 55 + 1e-9 && res(400) < 80, "resilience goes on past 50 % and stays below 80 %");
  // A stat that sits on its limit at the reference level offers no step: nothing would change.
  test::equal(
      findStep(s->ctx->pricing, base::make<BuildRequest>({.augments = {{"critChance", 20}}, .programs = base::Array<base::Ref<ProgramDef>>{}}),
               "stat:critChance:up", DEFAULT_CATALOGUE()),
      base::none);
  test::ok(findStep(s->ctx->pricing, base::make<BuildRequest>({.augments = {{"critChance", 21}}, .programs = base::Array<base::Ref<ProgramDef>>{}}),
                    "stat:critChance:down", DEFAULT_CATALOGUE()));
}

CL_TEST("uncapped: an amount and its scaling can be bought past the old maximum; scaling stays tied to the base") {
  const auto s = scene();
  const auto big =
      active("big", {base::JsonObject{{"block", "del.target_enemy"},
                                      {"range", 8},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"},
                                                                                   {"amount", base::JsonObject{{"flat", 20000}, {"weaponPower", 12}}},
                                                                                   {"type", "override"}}}}}});
  const auto r = compileProgram(base::toJson(big), BLOCKS(), s->ctx->rules->programs);
  test::ok(r->program, r->errors.join(" | "));
  test::ok(!compileProgram(base::toJson(active("huge", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 2'000'000}, {"type", "override"}}})),
                           BLOCKS(), s->ctx->rules->programs)
                ->program,
           "the engineering limit still holds");
  test::equal(amountScaledCap(100, 5000), 850);
  test::equal(amountScaledCap(20000, 5000), 100350, "the scaled part grows with the base, without a ceiling of its own");
  // The catalogue keeps offering the base and the scaling of a starter far past the old maxima, at rising prices.
  auto build = findStep(s->ctx->pricing, EMPTY(), "add:needle", DEFAULT_CATALOGUE())->build;
  double price = buildPrice(s->ctx, base::toJson(build));
  for (double i = 0; i < 400; i++) {
    const auto step = findFlatUp(s, build);
    test::ok(step, base::cat("step ", i, " of the base amount is offered"));
    test::ok(step->cost >= 1 && step->price > price);
    price = step->price;
    build = step->build;
  }
}

static base::Null<base::Ref<CatalogueStep>> findFlatUp(base::Ref<Scene> s, base::Ref<BuildRequest> build) {
  const auto id = build->programs.orElse({})[0]->id;
  const base::Array<std::string> probe{base::cat("prog:", id, ":root.do[0].onHit[0]:amount.flat:up"),
                                       base::cat("prog:", id, ":root.do[0].effects[0]:amount.flat:up")};
  for (const auto& stepId : probe) {
    const auto step = findStep(s->ctx->pricing, build, stepId, DEFAULT_CATALOGUE());
    if (step) return step;
  }
  return base::none;
}

}  // namespace cl::sim
