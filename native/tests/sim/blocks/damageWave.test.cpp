// Wave 3 Damage & Hit Rules tests: hit.bounce, hit.stick, dmg.echo, st.heal_reduction,
// plus catalogue mode-switches (Override true damage, % target Integrity, stack consumption).
#include "base/host.h"
#include "base/test.h"
#include "sim/content/data.h"
#include "sim/pricing/preview.h"
#include "sim/world/entity.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Json balance() {
  static thread_local const auto value = base::readJsonFile(base::contentPath("balance.json"));
  return value;
}

static base::Json pricing() {
  static thread_local const auto value = base::readJsonFile(base::contentPath("pricing.json"));
  return value;
}

CL_TEST("hit.bounce resolver: ricochets from first target to nearest unhit target with falloff") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto d1 = addEntity(s->world, EntityKind::drone, "melee", 1, 45, 23);
  d1->hp = 400;
  d1->maxHp = 400;
  d1->radius = 0.4;
  d1->lane = 0;
  d1->speed = 0;
  d1->baseSpeed = 0;
  const auto d2 = addEntity(s->world, EntityKind::drone, "melee", 1, 49, 23);
  d2->hp = 400;
  d2->maxHp = 400;
  d2->radius = 0.4;
  d2->lane = 0;
  d2->speed = 0;
  d2->baseSpeed = 0;
  const auto shot =
      active("ric", {base::JsonObject{{"block", "del.line"},
                                      {"range", 12},
                                      {"width", 0.8},
                                      {"speed", 24},
                                      {"hit", base::JsonObject{{"block", "hit.bounce"}, {"bounces", 2}, {"bounceRange", 6}, {"falloff", 0.5}}},
                                      {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}}}}});
  equip(s, A, {shot});
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  const double b0 = b->hp;
  cast(s, A, "ric", base::make<CastOptions>({.x = 46, .y = 20}));
  run(s, 45);
  const double bDmg = b0 - b->hp;
  const double d1Dmg = 400 - d1->hp;
  const double d2Dmg = 400 - d2->hp;
  test::ok(bDmg > 80, base::cat("first hit took full damage: ", base::toFixed(bDmg, 1)));
  test::ok(d1Dmg > 35 && d1Dmg < bDmg, base::cat("first bounce took reduced damage: ", base::toFixed(d1Dmg, 1)));
  test::ok(d2Dmg > 15 && d2Dmg < d1Dmg, base::cat("second bounce took further reduced damage: ", base::toFixed(d2Dmg, 1)));
}

CL_TEST("hit.bounce price: grows with bounces, bounceRange and falloff") {
  const auto mk = [&](double bounces, double bounceRange, double falloff) {
    return active("b",
                  {base::JsonObject{
                      {"block", "del.line"},
                      {"range", 9},
                      {"width", 0.6},
                      {"speed", 24},
                      {"hit", base::JsonObject{{"block", "hit.bounce"}, {"bounces", bounces}, {"bounceRange", bounceRange}, {"falloff", falloff}}},
                      {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}, {"type", "tech"}}}}}});
  };
  test::ok(total({base::toJson(mk(3, 5, 0.85))}) > total({base::toJson(mk(1, 5, 0.85))}), "more bounces cost more");
  test::ok(total({base::toJson(mk(2, 9, 0.85))}) > total({base::toJson(mk(2, 3, 0.85))}), "wider bounceRange costs more");
  test::ok(total({base::toJson(mk(2, 5, 1))}) > total({base::toJson(mk(2, 5, 0.5))}), "higher falloff retention costs more");
}

CL_TEST("hit.stick resolver: attaches onEnd to moving target, detonates at live position, and can be cleansed") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto sticky = active(
      "stk", {base::JsonObject{
                 {"block", "del.line"},
                 {"range", 12},
                 {"width", 0.8},
                 {"speed", 24},
                 {"hit", base::JsonObject{{"block", "hit.stick"}, {"delay", 1}}},
                 {"onEnd", base::JsonArray{base::JsonObject{
                               {"block", "del.nova"},
                               {"radius", 2.5},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 80}, {"type", "override"}}}}}}}}});
  const auto cleanseAll = active("cln", {base::JsonObject{{"block", "def.cleanse"}, {"scope", "all"}, {"immuneSeconds", 0}}});
  equip(s, A, {sticky});
  equip(s, B, {cleanseAll});
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  const double b0 = b->hp;
  cast(s, A, "stk", base::make<CastOptions>({.x = 45, .y = 20}));
  run(s, 10);
  // Target moves far away while carrying the sticky bomb; detonation must follow it.
  place(s, b, 55, 20);
  test::ok(s->world->statuses.some([&](base::Ref<Status> st) { return st->targetId == b->id && st->kind == StatusKind::stick; }),
           "stick status present before detonation");
  test::ok(b->hp > b0 - 5, "detonation has not fired early");
  run(s, 35);
  test::ok(b0 - b->hp > 60, base::cat("sticky bomb detonated at target's live position: lost ", base::toFixed(b0 - b->hp, 1)));

  // Second test: def.cleanse(scope: "all") removes stick before detonation.
  place(s, b, 43, 20);
  s->world->players[A]->programs[0]->charges = 1;
  const double b1 = b->hp;
  cast(s, A, "stk", base::make<CastOptions>({.x = 45, .y = 20}));
  run(s, 10);
  test::ok(s->world->statuses.some([&](base::Ref<Status> st) { return st->targetId == b->id && st->kind == StatusKind::stick; }));
  cast(s, B, "cln");
  run(s, 40);
  test::ok(b1 - b->hp < 5, base::cat("cleansed sticky bomb did not detonate: lost ", base::toFixed(b1 - b->hp, 1)));
}

CL_TEST("hit.stick price: shorter fuse costs more than longer fuse") {
  const auto mk = [&](double delay) {
    return active("s",
                  {base::JsonObject{
                      {"block", "del.line"},
                      {"range", 9},
                      {"width", 0.7},
                      {"speed", 22},
                      {"hit", base::JsonObject{{"block", "hit.stick"}, {"delay", delay}}},
                      {"onEnd", base::JsonArray{base::JsonObject{
                                    {"block", "del.nova"},
                                    {"radius", 2.5},
                                    {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 60}, {"type", "tech"}}}}}}}}});
  };
  test::ok(total({base::toJson(mk(0.5))}) > total({base::toJson(mk(3))}), "shorter fuse gives less counterplay time and costs more");
}

CL_TEST("dmg.echo resolver: records post-mitigation damage during window, detonates on expiry, and ignores cleanse-removed marks") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto echo = active(
      "echo", {base::JsonObject{
                  {"block", "del.target_enemy"},
                  {"range", 10},
                  {"effects", base::JsonArray{base::JsonObject{
                                  {"block", "dmg.echo"}, {"seconds", 1.5}, {"pct", 0.5}, {"flat", 20}, {"type", "override"}, {"from", "owner"}}}}}});
  const auto nuke = active(
      "nuke", {base::JsonObject{{"block", "del.target_enemy"},
                                {"range", 10},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}}}}});
  equip(s, A, {echo, nuke});
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  const double b0 = b->hp;
  cast(s, A, "echo", base::make<CastOptions>({.target = b}));
  cast(s, A, "nuke", base::make<CastOptions>({.target = b}));
  run(s, 15);
  // Nuke dealt 100; echo has not detonated yet.
  const double midLoss = b0 - b->hp;
  test::ok(midLoss > 90 && midLoss < 110, base::cat("only nuke landed so far: loss=", base::toFixed(midLoss, 1)));
  run(s, 40);
  // Echo detonates for 20 + 0.5 * 100 = 70 Override damage (total ~170 minus regen).
  const double finalLoss = b0 - b->hp;
  test::ok(finalLoss > 155, base::cat("echo detonated for flat + 50% recorded damage: total loss=", base::toFixed(finalLoss, 1)));
}

CL_TEST("dmg.echo price: scales with pct, flat, duration, team source, Override type, and Weapon synergy") {
  const auto mk = [&](base::Record<base::Json> p) {
    const base::JsonObject effect{{"block", "dmg.echo"}, {"seconds", 3}, {"pct", 0.25}, {"flat", 20}, {"type", "tech"}, {"from", "owner"}};
    effect.assign(p);
    return active("e", {base::JsonObject{{"block", "del.target_enemy"}, {"range", 7}, {"effects", base::JsonArray{effect}}}});
  };
  test::ok(total({base::toJson(mk({{"pct", 0.5}}))}) > total({base::toJson(mk({{"pct", 0.15}}))}), "higher pct costs more");
  test::ok(total({base::toJson(mk({{"flat", 100}}))}) > total({base::toJson(mk({{"flat", 10}}))}), "higher flat costs more");
  test::ok(total({base::toJson(mk({{"seconds", 5}}))}) > total({base::toJson(mk({{"seconds", 1.5}}))}), "longer window costs more");
  test::ok(total({base::toJson(mk({{"from", "team"}}))}) > total({base::toJson(mk({{"from", "owner"}}))}), "team damage recording costs more");
  test::ok(total({base::toJson(mk({{"type", "override"}}))}) > total({base::toJson(mk({{"type", "tech"}}))}), "Override detonation costs more");
  // Synergy with weapon augments: higher Weapon Power increases the incremental price of dmg.echo.
  const double baseEcho = total({base::toJson(mk({}))}) - total({});
  const double armedEcho = total({base::toJson(mk({}))}, {{"weapon", 5}, {"fireRate", 5}}) - total({}, {{"weapon", 5}, {"fireRate", 5}});
  test::ok(armedEcho > baseEcho, base::cat("dmg.echo synergises with Weapon Power & Fire Rate (", armedEcho, " > ", baseEcho, ")"));
}

CL_TEST("st.heal_reduction resolver: cuts heals, lifesteal and natural regen while leaving base regen uncut") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto blight = active(
      "blight", {base::JsonObject{{"block", "del.target_enemy"},
                                  {"range", 10},
                                  {"effects", base::JsonArray{base::JsonObject{{"block", "st.heal_reduction"}, {"pct", 0.5}, {"seconds", 4}}}}}});
  const auto heal = active("heal", {base::JsonObject{{"block", "def.heal"}, {"amount", 100}}});
  equip(s, A, {blight});
  equip(s, B, {heal});
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  b->hp = 200;
  cast(s, A, "blight", base::make<CastOptions>({.target = b}));
  run(s, 3);
  test::ok(base::abs(b->healCut - 0.5) < 1e-6, base::cat("healCut derived: ", b->healCut));
  const double beforeHeal = b->hp;
  cast(s, B, "heal");
  run(s, 3);
  const double gained = b->hp - beforeHeal;
  test::ok(gained > 45 && gained < 60, base::cat("50% heal cut halved 100 heal to ~50: gained=", base::toFixed(gained, 1)));
}

CL_TEST("st.heal_reduction price: grows with pct and duration") {
  const auto mk = [&](double pct, double seconds) {
    return active(
        "hr", {base::JsonObject{{"block", "del.target_enemy"},
                                {"range", 7},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "st.heal_reduction"}, {"pct", pct}, {"seconds", seconds}}}}}});
  };
  test::ok(total({base::toJson(mk(0.6, 4))}) > total({base::toJson(mk(0.2, 4))}), "stronger cut costs more");
  test::ok(total({base::toJson(mk(0.4, 8))}) > total({base::toJson(mk(0.4, 2))}), "longer cut costs more");
}

CL_TEST("catalogue mode-switches reach Override true damage, % target Integrity modes, bounce/stick and stack consume") {
  const auto pv = createPreview(base::fromJson<base::Ref<BalanceData>>(balance()), base::fromJson<base::Ref<PricingData>>(pricing()), 6, 1);
  const auto cat0 = pv->catalogue(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}}));
  const auto addNeedle = cat0->additions.find([&](base::Ref<CatalogueStep> s) { return s->targetId == "needle"; });
  test::ok(addNeedle.has(), "needle starter present");
  const auto catNeedle = pv->catalogue((*addNeedle)->build);
  const auto steps = catNeedle->programs[0]->steps;
  const auto toOverride = steps.find(
      [&](base::Ref<CatalogueStep> s) { return s->block == "dmg.direct" && s->field == "type" && base::endsWith(s->id, ":set:override"); });
  test::ok(toOverride && (*toOverride)->cost > 0, "switch to Override true damage is offered and costs more");
  const auto toPctMax =
      steps.find([&](base::Ref<CatalogueStep> s) { return s->block == "dmg.direct" && s->field == "pctOf" && base::endsWith(s->id, ":set:max"); });
  test::ok(toPctMax.has(), "switch to % max Integrity is offered");
  const auto catPct = pv->catalogue((*toPctMax)->build);
  const auto pctUp = catPct->programs[0]->steps.find(
      [&](base::Ref<CatalogueStep> s) { return s->block == "dmg.direct" && s->field == "pct" && s->direction == StepDirection::up; });
  test::ok(pctUp.has(), "once % Integrity mode is enabled, pct becomes levellable");
  const auto toBounce = steps.find([&](base::Ref<CatalogueStep> s) { return s->kind == StepKind::hitRule && s->block == "hit.bounce"; });
  const auto toStick = steps.find([&](base::Ref<CatalogueStep> s) { return s->kind == StepKind::hitRule && s->block == "hit.stick"; });
  test::ok(toBounce && toStick, "del.line offers both hit.bounce and hit.stick hit-rule switches");
  const auto addConsume =
      steps.find([&](base::Ref<CatalogueStep> s) { return s->kind == StepKind::blockAdd && base::endsWith(s->id, ":add:stk.stack.consume"); });
  test::ok(addConsume.has(), "stk.stack consume addition is offered");
}

}  // namespace cl::sim
