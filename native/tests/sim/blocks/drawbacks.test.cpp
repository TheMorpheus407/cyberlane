// Costs and chosen drawbacks added with the price revision: Credits per use, silence, vulnerability, giving the
// own position away, and the rules confirmed for blinks (possible while rooted, not while stunned or
// knocked up).
#include <tuple>

#include "base/test.h"
#include "sim/context.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Json time(double secs);
static base::Json self(base::JsonArray effects);
static double hitWith(base::Ref<Scene> s, base::Ref<Entity> attacker, base::Ref<Entity> target);

static base::Json time(double secs) {
  return base::JsonObject{
      {"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", secs}}}}};
}

static base::Json self(base::JsonArray effects) {
  return base::JsonObject{{"block", "del.self"}, {"effects", effects}};
}

CL_TEST("mob.blink resolver: a blink is possible while rooted and impossible while stunned or knocked up") {
  for (const auto& [block, flag, reason] : base::Array<std::tuple<std::string, double, base::Null<std::string>>>{
           {"cc.root", CC_ROOT, base::none}, {"cc.stun", CC_STUN, std::string("disabled")}, {"cc.airborne", CC_AIRBORNE, std::string("disabled")}}) {
    const auto s = duel(5);
    const auto b = operative(s, B);
    equip(s, A, {targeted("hold", {base::JsonObject{{"block", block}, {"seconds", 2}}})});
    equip(s, B, {active("blink", {base::JsonObject{{"block", "mob.blink"}, {"distance", 5}}})});
    cast(s, A, "hold", base::make<CastOptions>({.target = b}), 1);
    test::equal(base::bitAnd(b->cc, flag), flag, block);
    const double x = b->x;
    const auto r = cast(s, B, "blink", base::make<CastOptions>({.x = 60, .y = 17}), 1);
    test::equal(r->reason, reason, base::cat(block, ": the cast is ", reason == base::none ? "accepted" : "refused"));
    test::equal(base::abs(b->x - x) > 4, reason == base::none, base::cat(block, ": ", reason == base::none ? "it moved" : "it stayed"));
    // A refused cast spends nothing.
    if (reason != base::none) test::equal(programState(s, B, "blink")->charges, 1);
  }
}

CL_TEST("res.cost resolver: Credits per use are taken from the owner, told privately, and a use without them is refused") {
  const auto s = duel(5);
  const auto b = operative(s, B);
  equip(s, A, {targeted("paid", {HIT_50()}, 10, {{"cost", base::JsonObject{{"block", "res.cost"}, {"credits", 120}}}})});
  const auto p = s->world->players[A];
  // Passive income keeps running while the test casts; what is checked is the step of 120.
  p->credits = 300;
  const double spentBefore = p->spent;
  test::equal(cast(s, A, "paid", base::make<CastOptions>({.target = b}), 1)->reason, base::none);
  test::ok(p->credits >= 180 && p->credits < 190, base::str(p->credits));
  test::equal(p->spent, spentBefore, "it is not a purchase: the build's price is untouched");
  test::deepEqual(privateEvents(s, A, "credits")
                      .filter([&](base::Record<base::Json> e) { return e.get("reason").orElse(base::Json{}) == "programCost"; })
                      .map([&](base::Record<base::Json> e) { return e["amount"]; }),
                  base::JsonArray{-120});
  test::equal(privateEvents(s, B, "credits")
                  .filter([&](base::Record<base::Json> e) { return e.get("reason").orElse(base::Json{}) == "programCost"; })
                  .length(),
              0, "the other side is not told");
  recharge(s, A);
  p->credits = 60;
  const double before = b->hp;
  test::equal(cast(s, A, "paid", base::make<CastOptions>({.target = b}), 1)->reason, "noCredits");
  test::equal(programState(s, A, "paid")->charges, 1, "the charge stays");
  test::ok(p->credits >= 60 && p->credits < 70 && b->hp >= before, "nothing is spent and nothing happens");
  // Credits are a cost per use, not an upkeep, and they are whole.
  test::match(errorsOf(base::JsonObject{{"id", "t"},
                                        {"root", base::JsonObject{{"block", "act.toggle"},
                                                                  {"charges", time(4)},
                                                                  {"upkeep", base::JsonObject{{"block", "res.cost"}, {"credits", 5}}},
                                                                  {"while", base::JsonArray{base::JsonObject{
                                                                                {"block", "st.buff"}, {"stat", "plating"}, {"amount", 10}}}}}}})
                  .join(" "),
              "Credits cannot be an upkeep");
  test::match(errorsOf(base::toJson(targeted("x", {HIT_50()}, 10, {{"cost", base::JsonObject{{"block", "res.cost"}, {"credits", 1.5}}}}))).join(" "),
              "credits");
  test::equal(compiled(base::toJson(targeted("x", {HIT_50()})))->cost->credits, 0);
}

CL_TEST("res.cost price: Credits per use lower the price by the expected uses, capped at a quarter of the Program") {
  const auto nuke = [&](double credits, double secs = 10) {
    return base::toJson(
        targeted("z", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 300}}}, 10,
                 credits > 0 ? base::JsonObject{{"charges", time(secs)}, {"cost", base::JsonObject{{"block", "res.cost"}, {"credits", credits}}}}
                             : base::JsonObject{{"charges", time(secs)}}));
  };
  const double plain = total({nuke(0)});
  const double small = total({nuke(10)});
  const double large = total({nuke(2000)});
  test::ok(small < plain && large < small, base::cat(plain, " ", small, " ", large));
  // 10 Credits x g (fightsPerMinute + fightShare * 6) x creditCostMinutes x creditCostShare.
  const double g10 = DEFAULT_PRICING()->coefficients["fightsPerMinute"]->value + DEFAULT_PRICING()->coefficients["fightShare"]->value * 6;
  const double expectedSmall =
      10 * g10 * DEFAULT_PRICING()->coefficients["creditCostMinutes"]->value * DEFAULT_PRICING()->coefficients["creditCostShare"]->value;
  test::ok(base::abs(plain - small - expectedSmall) <= 1.5, base::cat(plain - small, " vs ", expectedSmall));
  // The cap is on what the Program itself is worth; the burst term (damage per fight, squared) is not a part of
  // that and no cost changes it, so the comparison is made before it.
  // The cap is on the Program's variable value above the base fee (`programFloor` = 25), approached smoothly.
  const double keep = 1 - DEFAULT_PRICING()->coefficients["creditCostCap"]->value;
  const double plainVar = withoutBurst({nuke(0)}) - 25;
  const double largeVar = withoutBurst({nuke(2000)}) - 25;
  test::ok(largeVar >= plainVar * keep - 1.5 && largeVar <= plainVar * (keep + 0.05) + 1.5,
           base::cat("three quarters of variable price remain: ", largeVar, " of ", plainVar));
  // A rare, decisive Program pays rarely, so its discount is small.
  const double rare = total({nuke(0, 120)}) - total({nuke(60, 120)});
  const double often = total({nuke(0, 6)}) - total({nuke(60, 6)});
  test::ok(rare < often / 4 && rare > 0, base::cat(rare, " against ", often));
  // Together with other costs the cap on runtime costs holds: never more than half.
  const double stacked = total(
      {base::toJson(targeted("z", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 300}}}, 10,
                             {{"cost", base::JsonObject{{"block", "res.cost"}, {"credits", 2000}, {"bandwidth", 1000}, {"integrity", 500}}}}))});
  test::ok(stacked >= plain * 0.5 - 1, base::cat(stacked, " of ", plain));
  test::ok(lineCredits(price({nuke(40)}), "z", "res.cost") < 0);
}

CL_TEST("cc.silence resolver: no Program casts for its duration; walking, attacking and Daemons go on") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {targeted("hush", {base::JsonObject{{"block", "cc.silence"}, {"seconds", 2}}})});
  equip(s, B,
        {targeted("zap", {HIT_50()}),
         base::make<ProgramDef>(
             {.id = "sting",
              .root =
                  base::JsonObject{{"block", "act.passive"},
                                   {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                                                {"effects", base::JsonArray{base::JsonObject{
                                                                                {"block", "dmg.direct"}, {"amount", 30}, {"type", "override"}}}}}}}}),
         base::make<ProgramDef>(
             {.id = "tog",
              .root = base::JsonObject{{"block", "act.toggle"},
                                       {"charges", time(1)},
                                       {"while", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "plating"}, {"amount", 10}}}}}})});
  test::equal(cast(s, B, "tog", base::make<CastOptions>({}), 1)->reason, base::none);
  cast(s, A, "hush", base::make<CastOptions>({.target = b}), 1);
  test::equal(cast(s, B, "zap", base::make<CastOptions>({.target = a}))->reason, "silenced");
  test::equal(programState(s, B, "zap")->charges, 1, "nothing is spent");
  test::equal(cast(s, B, "tog", base::make<CastOptions>({}), 1)->reason, base::none, "a toggle that is on can be switched off");
  const double x = b->x;
  send(s, B, base::make<CommandMove>({.x = b->x + 3, .y = b->y}));
  run(s, seconds(s, 0.5));
  test::ok(b->x > x + 1, "it walks");
  const double log = hitWith(s, b, a);
  test::ok(log >= 30, "its on-hit Daemon still fires");
  run(s, seconds(s, 2));
  test::equal(cast(s, B, "zap", base::make<CastOptions>({.target = a}))->reason, base::none, "and after two seconds it casts again");
}

static double hitWith(base::Ref<Scene> s, base::Ref<Entity> attacker, base::Ref<Entity> target) {
  const double before = target->hp;
  hit(s, target, 10, attacker, DamageType::override_, SourceKind::basicAttack);
  run(s, 3);
  return before - target->hp;
}

CL_TEST("cc.silence price: a silence costs less than a stun; on oneself it is worth what it keeps the build from casting") {
  test::ok(total({base::toJson(targeted("z", {base::JsonObject{{"block", "cc.silence"}, {"seconds", 2}}}))}) <
           total({base::toJson(targeted("z", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 2}}}))}) / 2);
  const auto nuke = [&](base::JsonArray extra = {}) {
    return base::toJson(
        active("nuke", base::JsonArray{base::JsonObject{{"block", "del.target_enemy"},
                                                        {"range", 10},
                                                        {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 300}}}}}}
                           .concat(extra)));
  };
  const auto other = targeted("other", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 200}}});
  const auto quiet = nuke({self({base::JsonObject{{"block", "cc.silence"}, {"seconds", 4}}})});
  // Alone there is nothing else to cast: the drawback costs nothing and earns nothing.
  test::equal(total({quiet}), total({nuke()}));
  // With another Program in the build it is a real drawback.
  const double saved = total({nuke(), base::toJson(other)}) - total({quiet, base::toJson(other)});
  test::ok(saved > 20, base::str(saved));
  test::ok(total({quiet, base::toJson(other)}) >= total({base::toJson(other)}) + total({nuke()}) * 0.6 - 1, "the cap on drawbacks holds");
  // Passive Programs are not silenced, so they do not count.
  const auto daemon = base::JsonObject{
      {"id", "d"},
      {"root",
       base::JsonObject{{"block", "act.passive"},
                        {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                                     {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}}}}}}}}};
  test::equal(total({quiet, daemon}), total({nuke(), daemon}));
}

CL_TEST("st.vulnerable resolver: the unit takes more damage of every kind for the duration; the strongest applies") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A,
        {targeted("mark", {base::JsonObject{{"block", "st.vulnerable"}, {"pct", 0.5}, {"seconds", 3}}}),
         targeted("mark2", {base::JsonObject{{"block", "st.vulnerable"}, {"pct", 0.2}, {"seconds", 3}}}),
         targeted("zap", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}})});
  const double plain = totalDamage(cast(s, A, "zap", base::make<CastOptions>({.target = b}), 2)->log, b);
  recharge(s, A);
  cast(s, A, "mark", base::make<CastOptions>({.target = b}), 1);
  cast(s, A, "mark2", base::make<CastOptions>({.target = b}), 1);
  test::deepEqual(base::bitAnd(b->cc, base::bitOr(base::bitOr(CC_STUN, CC_ROOT), CC_AIRBORNE)), 0.0, "it is not control: the unit acts freely");
  const double more = totalDamage(cast(s, A, "zap", base::make<CastOptions>({.target = b}), 2)->log, b);
  test::ok(base::abs(more - plain * 1.5) < 0.01, base::cat(more, " against ", plain));
  const double before = b->hp;
  hit(s, b, 40, a, DamageType::override_, SourceKind::basicAttack);
  run(s, 2);
  test::ok(base::abs(before - b->hp - 60) < 2.5, "basic attacks too");
  run(s, seconds(s, 3));
  recharge(s, A);
  test::ok(base::abs(totalDamage(cast(s, A, "zap", base::make<CastOptions>({.target = b}), 2)->log, b) - plain) < 0.01, "and it ends");
}

CL_TEST("st.vulnerable price: stronger and longer cost more; on oneself it lowers the price within the cap") {
  const auto v = [&](double pct, double secs) {
    return total({base::toJson(targeted("z", {base::JsonObject{{"block", "st.vulnerable"}, {"pct", pct}, {"seconds", secs}}}))});
  };
  test::ok(v(0.2, 3) < v(0.4, 3) && v(0.4, 3) < v(0.4, 6));
  const auto nuke = [&](base::JsonArray extra = {}) {
    return base::toJson(
        active("nuke", base::JsonArray{base::JsonObject{{"block", "del.target_enemy"},
                                                        {"range", 10},
                                                        {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 300}}}}}}
                           .concat(extra)));
  };
  const double plain = total({nuke()});
  const double exposed = total({nuke({self({base::JsonObject{{"block", "st.vulnerable"}, {"pct", 0.3}, {"seconds", 4}}})})});
  const double reckless = total({nuke({self({base::JsonObject{{"block", "st.vulnerable"}, {"pct", 1}, {"seconds", 20}},
                                             base::JsonObject{{"block", "cc.slow"}, {"pct", 0.9}, {"seconds", 10}}})})});
  test::ok(exposed < plain && reckless < exposed);
  test::ok(reckless >= plain * 0.6 - 1, "drawbacks never pay for more than 40 % of a Program");
}

CL_TEST("vis.reveal resolver: inside del.self the owner gives its position away to the other team") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  equip(s, A,
        {active("flare",
                {base::JsonObject{{"block", "def.heal"}, {"amount", 10}}, self({base::JsonObject{{"block", "vis.reveal"}, {"seconds", 3}}})})});
  // Far from every enemy eye.
  place(s, a, 8, 17);
  place(s, operative(s, B), 64, 17);
  run(s, 2);
  test::equal(seenByTeam(a, 1), false);
  cast(s, A, "flare", base::make<CastOptions>({}), 2);
  test::equal(seenByTeam(a, 1), true, "team B sees it through the fog");
  run(s, seconds(s, 3) + 2);
  test::equal(seenByTeam(a, 1), false, "for three seconds");
}

CL_TEST("vis.reveal price: giving the own position away is a small drawback") {
  const double plain = total({base::toJson(active("z", {base::JsonObject{{"block", "def.heal"}, {"amount", 300}}}))});
  const double shown = total({base::toJson(
      active("z", {base::JsonObject{{"block", "def.heal"}, {"amount", 300}}, self({base::JsonObject{{"block", "vis.reveal"}, {"seconds", 10}}})}))});
  test::ok(shown < plain && shown > plain * 0.85, base::cat(shown, " against ", plain));
}

CL_TEST("pricing: a drawback that costs its owner nothing earns no discount") {
  const base::Json strike = base::JsonObject{
      {"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 60}}}}};
  // A channel keeps its owner in place for three seconds anyway: a self-root of that length is no drawback.
  const auto channel = [&](base::JsonArray extra) {
    return base::JsonObject{{"id", "c"},
                            {"root", base::JsonObject{{"block", "act.channel"},
                                                      {"seconds", 3},
                                                      {"interval", 0.5},
                                                      {"charges", time(12)},
                                                      {"onStart", extra},
                                                      {"onTick", base::JsonArray{strike}}}}};
  };
  test::equal(total({channel({self({base::JsonObject{{"block", "cc.root"}, {"seconds", 3}}})})}), total({channel({})}));
  test::equal(total({channel({self({base::JsonObject{{"block", "cc.slow"}, {"pct", 0.8}, {"seconds", 2.5}}})})}), total({channel({})}));
  // Beyond the channel it is one, for the seconds beyond.
  const double longer = total({channel({self({base::JsonObject{{"block", "cc.root"}, {"seconds", 6}}})})});
  test::ok(longer < total({channel({})}));
  // The same root on an instant cast is a drawback in full, and the wind-up of a cast takes its length off.
  const auto instant = [&](double castTime, base::JsonArray extra) {
    return base::toJson(active("a", base::JsonArray{strike}.concat(extra), {{"castTime", castTime}, {"charges", time(12)}}));
  };
  const double full = total({instant(0, {})}) - total({instant(0, {self({base::JsonObject{{"block", "cc.root"}, {"seconds", 2}}})})});
  const double wound = total({instant(1.5, {})}) - total({instant(1.5, {self({base::JsonObject{{"block", "cc.root"}, {"seconds", 2}}})})});
  test::ok(full > 0 && wound > 0 && wound < full * 0.6, base::cat(full, " ", wound));
}

CL_TEST("cc.stun resolver: control fatigue is on by default (6 s, 0.5x) and can be switched off in balance data") {
  const auto stunFor = [&](base::Ref<Scene> s, std::string program) {
    const auto b = operative(s, B);
    cast(s, A, program, base::make<CastOptions>({.target = b}), 0);
    double ticks = 0;
    while (base::bitAnd(b->cc, base::bitOr(CC_STUN, CC_AIRBORNE)) != 0 && ticks < 300) {
      run(s, 1);
      ticks++;
    }
    return ticks;
  };
  const base::Array<base::Ref<ProgramDef>> kit = {targeted("one", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}}),
                                                  targeted("two", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}}),
                                                  targeted("up", {base::JsonObject{{"block", "cc.airborne"}, {"seconds", 1}}}),
                                                  targeted("root", {base::JsonObject{{"block", "cc.root"}, {"seconds", 1}}})};
  // Switched off in balance data: every stun lasts its full second, however close they follow each other.
  const auto plain =
      duel(5, base::make<SceneOptions>(
                  {.balance = base::JsonObject{{"programs", base::JsonObject{{"controlFatigueSeconds", 0}, {"controlFatigueFactor", 0.5}}}}}));
  equip(plain, A, kit);
  const double full = stunFor(plain, "one");
  test::ok(full >= 29 && full <= 31, base::str(full));
  test::equal(stunFor(plain, "two"), full);
  test::equal(operative(plain, B)->statusCount, 0, "and no marker is left");
  // As shipped (6 s, 0.5x): half, then a quarter, for stuns and knock-ups alike; a root is not touched.
  const auto s = duel(5);
  equip(s, A, kit);
  const auto b = operative(s, B);
  test::equal(stunFor(s, "one"), full, "the first one lasts its full length");
  const double second = stunFor(s, "two");
  test::ok(base::abs(second - full / 2) <= 1, base::cat("the second lasts half: ", second));
  const double third = stunFor(s, "up");
  test::ok(base::abs(third - full / 4) <= 1, base::cat("a knock-up counts the same way: ", third));
  cast(s, A, "root", base::make<CastOptions>({.target = b}), 1);
  test::equal(base::bitAnd(b->cc, CC_ROOT), CC_ROOT);
  run(s, 20);
  test::equal(base::bitAnd(b->cc, CC_ROOT), CC_ROOT, "the root still lasts its second");
  // Six seconds after the last hard control the marker is gone and the next stun is whole again.
  run(s, seconds(s, 7));
  recharge(s, A);
  test::equal(stunFor(s, "one"), full);
}

}  // namespace cl::sim
