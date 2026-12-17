// The terms the price revision added (docs/design/programs.md, chapter 9): siege value of stats and Programs,
// on-hit Daemons priced by the classes they work on, control priced as what it enables, chains of control,
// recharge rates from measurements. For every new term: splitting one behaviour over several Programs is never
// cheaper, and a rebuild of equal value costs nothing.
#include "base/regex.h"
#include "base/test.h"
#include "sim/context.h"
#include "sim/pricing/preview.h"
#include "sim/systems/transaction.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Json time(double seconds, double max = 1);
static base::JsonObject c();
static base::Json aimedAt(std::string id, base::JsonArray effects, base::Array<std::string> affects, base::JsonObject extra = c());
static double term(base::Ref<PriceBreakdown> b, base::RegExp re);
static base::Json daemon(std::string id, base::Array<std::string> affects, double amount = 20, double every = 1);

static base::Json time(double seconds, double max) {
  return base::JsonObject{
      {"block", "act.charges"}, {"max", max}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", seconds}}}}};
}

static base::JsonObject c() {
  static thread_local const base::JsonObject value{{"charges", time(10)}};
  return value;
}

/** A targeted Program whose delivery touches the given classes. */
static base::Json aimedAt(std::string id, base::JsonArray effects, base::Array<std::string> affects, base::JsonObject extra) {
  return base::toJson(
      active(id, {base::JsonObject{{"block", "del.target_enemy"}, {"range", 8}, {"affects", base::toJson(affects)}, {"effects", effects}}}, extra));
}

static double term(base::Ref<PriceBreakdown> b, base::RegExp re) {
  return b->lines.filter([&](base::Ref<PriceLine> l) { return re.test(l->term); })
      .reduce([](double s, base::Ref<PriceLine> l) { return s + l->credits; }, 0.0);
}

static base::Json daemon(std::string id, base::Array<std::string> affects, double amount, double every) {
  return base::JsonObject{
      {"id", id},
      {"root",
       base::JsonObject{{"block", "act.passive"},
                        {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                                     {"every", every},
                                                     {"affects", base::toJson(affects)},
                                                     {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", amount}}}}}}}}};
}

CL_TEST("pricing: basic attacks are priced by what they land on: Operatives, and the siege value on Drones and structures") {
  const auto b = price({}, {{"weapon", 2}, {"fireRate", 2}});
  const double attack = term(b, base::RegExp("^attack$"));
  const double siege = term(b, base::RegExp("^siege$"));
  test::ok(attack > 0 && siege > 0, base::cat(attack, " ", siege));
  test::ok(siege > attack, "most attacks land on Drones and structures, and that is where most of the price is");
  test::equal(base::round(attack + siege), b->total);
  // Weapon Power and Fire Rate still price each other: the product is in both terms.
  test::ok(total({}, {{"weapon", 2}, {"fireRate", 2}}) > total({}, {{"weapon", 2}}) + total({}, {{"fireRate", 2}}));
  // Defence has no siege value.
  test::equal(term(price({}, {{"integrity", 3}, {"plating", 2}}), base::RegExp("^siege$")), 0);
}

CL_TEST("pricing: an on-hit Daemon never drops below its effect floor and adds wave and siege terms for extra classes") {
  const double onOperatives = total({daemon("d", {"operative"})});
  const double onWaves = total({daemon("d", {"drone", "neutral"})});
  const double onStructures = total({daemon("d", {"structure"})});
  const double usual = total({daemon("d", {"operative", "drone", "neutral"})});
  const double everything = total({daemon("d", {"operative", "drone", "neutral", "structure"})});
  test::ok(onOperatives > 25 && onWaves >= onOperatives && onStructures >= onOperatives, base::cat(onOperatives, " ", onWaves, " ", onStructures));
  test::ok(usual >= onOperatives && everything >= usual, base::cat(onOperatives, " <= ", usual, " <= ", everything));
  // The Daemon's own lines; the burst term is the build's and appears only beyond burstFree points per fight.
  const auto b = price({daemon("d", {"operative", "drone", "neutral", "structure"})});
  test::deepEqual(b->programs[0]->lines.map([](base::Ref<PriceLine> l) { return l->term; }).filter([](std::string t) { return t != BURST; }).sort(),
                  base::Array<std::string>{"base Program fee", "on Drones and camps", "on structures", "value"});
  // More fire rate, more triggers, on every class.
  test::ok(total({daemon("d", {"structure"})}, {{"fireRate", 4}}) - total({}, {{"fireRate", 4}}) > onStructures);
  // Split: two Daemons of half the size cost what the one costs.
  test::ok(total({daemon("a", {"operative", "structure"}, 10), daemon("b", {"operative", "structure"}, 10)}) >=
           total({daemon("d", {"operative", "structure"}, 20)}) - 1);
}

CL_TEST("pricing: what a Program does to structures adds a siege term on top and never discounts base effect cost") {
  const auto shot = [&](base::Array<std::string> affects, double amount = 150) {
    const base::JsonObject extra{{"castTime", 0.3}};
    extra.assign(c());
    return base::toJson(active("s",
                               {base::JsonObject{{"block", "del.line"},
                                                 {"range", 12},
                                                 {"width", 1},
                                                 {"speed", 12},
                                                 {"affects", base::toJson(affects)},
                                                 {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", amount}}}}}},
                               extra));
  };
  const auto withStructures = price({shot({"operative", "structure"})});
  const auto without = price({shot({"operative"})});
  const double siege = lineCredits(withStructures, "s", "dmg.direct") - lineCredits(without, "s", "dmg.direct");
  test::ok(siege > 5, base::str(siege));
  test::ok(withStructures->programs[0]->lines.some([](base::Ref<PriceLine> l) { return l->term == "on structures"; }));
  test::equal(without->programs[0]->lines.filter([](base::Ref<PriceLine> l) { return l->term == "on structures"; }).length(), 0);
  // Narrowing `affects` to ["structure"] never lowers the price below ["operative"].
  test::ok(total({shot({"structure"})}) >= without->total, "structure-only never undercuts operative baseline");
  // Faster recharge increases total price strictly.
  const double targetedSiege = total({base::JsonObject{
      {"id", "s"},
      {"root", base::JsonObject{{"block", "act.active"},
                                {"charges", time(10)},
                                {"do", base::JsonArray{base::JsonObject{
                                           {"block", "del.target_enemy"},
                                           {"range", 12},
                                           {"affects", base::JsonArray{"structure"}},
                                           {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 150}}}}}}}}}}});
  const double fast =
      price({base::toJson(active("s",
                                 {base::JsonObject{{"block", "del.target_enemy"},
                                                   {"range", 12},
                                                   {"affects", base::JsonArray{"structure"}},
                                                   {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 150}}}}}},
                                 {{"charges", time(5)}}))})
          ->total;
  test::ok(fast > targetedSiege, base::cat(fast, " against ", targetedSiege));
  // Split in two halves: not cheaper.
  const auto t = shot({"structure"}, 75).asObject().clone();
  t.set("id", "t");
  test::ok(total({shot({"structure"}, 75), t}) >= total({shot({"structure"}, 150)}) - 1);
}

CL_TEST("pricing: control is priced as what it enables: it costs more on a build that deals more damage") {
  const auto stun = base::toJson(targeted("stun", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1.5}}}, 8, c()));
  const auto nuke = base::toJson(targeted("nuke", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 250}}}, 8, c()));
  const auto alone = price({stun});
  const double guarantees = term(alone, base::RegExp("^control guarantees"));
  test::ok(guarantees > 0, "even alone a stun guarantees the owner's basic attacks");
  // With weapons bought, the same stun costs more: the cross term grows with the build's damage.
  const double crossWeapons = total({stun}, {{"weapon", 6}, {"fireRate", 3}}) - total({}, {{"weapon", 6}, {"fireRate", 3}}) - total({stun});
  test::ok(crossWeapons > 50, base::str(crossWeapons));
  // With a damage Program in the build as well: more than the two apart, in either order of purchase.
  const double crossNuke = total({stun, nuke}) - total({stun}) - total({nuke});
  test::ok(crossNuke > 20, base::str(crossNuke));
  test::equal(total({stun, nuke}), total({nuke, stun}));
  // A root holds half as well as a stun, a slow by its strength; a push for the time of its flight.
  const auto g = [&](base::JsonArray effects) {
    return term(price({base::toJson(targeted("x", effects, 8, c()))}), base::RegExp("^control guarantees"));
  };
  test::ok(g({base::JsonObject{{"block", "cc.root"}, {"seconds", 1.5}}}) < guarantees &&
           g({base::JsonObject{{"block", "cc.root"}, {"seconds", 1.5}}}) > 0);
  test::ok(g({base::JsonObject{{"block", "cc.slow"}, {"pct", 0.4}, {"seconds", 1.5}}}) <
           g({base::JsonObject{{"block", "cc.root"}, {"seconds", 1.5}}}));
  test::ok(g({base::JsonObject{{"block", "cc.knockback"}, {"distance", 4}}}) > 0);
  // Control aimed at non-Operatives never drops its price to zero (invariant: Target classes).
  test::ok(total({aimedAt("x", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1.5}}}, {"drone"})}) >=
           total({aimedAt("x", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1.5}}}, {"operative"})}));
  // And a stun on oneself is a drawback, not control.
  test::equal(
      term(price({base::toJson(active(
               "x", {base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 1.5}}}}}},
               c()))}),
           base::RegExp("^control")),
      0);
}

CL_TEST("pricing: chains of control cost more than their sum, and a longer stun more than in proportion") {
  const auto stun = [&](std::string id, double seconds, base::Json charges = time(10)) {
    return base::toJson(targeted(id, {base::JsonObject{{"block", "cc.stun"}, {"seconds", seconds}}}, 8, {{"charges", charges}}));
  };
  const double one = total({stun("a", 1)});
  const double two = total({stun("a", 1), stun("b", 1)});
  test::ok(two > 2 * one + 30, base::cat("two stuns ", two, ", twice one ", 2 * one));
  const double three = total({stun("a", 1), stun("b", 1), stun("c", 1)});
  test::ok(three - two > two - one, "every further stun in the build costs more than the one before");
  const double long_ = total({stun("a", 2)});
  test::ok(long_ > 2 * one + 30, base::cat("2 s ", long_, ", twice 1 s ", 2 * one));
  // One long stun and the same seconds in two Programs differ only by the second Program's base fee (25).
  test::ok(base::abs(two - long_ - 25) <= 1, base::cat(long_, " ", two));
  // Rarely available control chains rarely.
  const double rare = total({stun("a", 1), stun("b", 1, time(120))}) - total({stun("a", 1)}) - total({stun("b", 1, time(120))});
  const double often = two - 2 * one;
  test::ok(rare > 0 && rare < often / 2, base::cat(rare, " ", often));
  test::ok(term(price({stun("a", 1), stun("b", 1)}), base::RegExp("^control chains")) > 0);
}

CL_TEST("pricing: splitting is never cheaper for the new terms") {
  const auto cmp = [&](base::JsonArray whole, base::JsonArray parts, std::string what, base::Record<double> aug = {}) {
    const double w = total(whole, aug);
    const double p = total(parts, aug);
    test::ok(p >= w - 1, base::cat(what, ": split ", p, ", whole ", w));
  };
  const auto stunNuke = [&](std::string id, double seconds, double amount) {
    return base::toJson(targeted(
        id, {base::JsonObject{{"block", "cc.stun"}, {"seconds", seconds}}, base::JsonObject{{"block", "dmg.direct"}, {"amount", amount}}}, 8, c()));
  };
  // Control and the damage it guarantees, in one Program or in two, with and without weapons.
  for (const auto& aug : base::Array<base::Record<double>>{{}, {{"weapon", 5}, {"fireRate", 2}}}) {
    cmp({stunNuke("a", 1.5, 200)},
        {base::toJson(targeted("a", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1.5}}}, 8, c())),
         base::toJson(targeted("b", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 200}}}, 8, c()))},
        "stun and damage", aug);
    cmp({stunNuke("a", 2, 200)}, {stunNuke("a", 1, 100), stunNuke("b", 1, 100)}, "a stun cut in two", aug);
    cmp({base::toJson(targeted(
            "a", {base::JsonObject{{"block", "cc.root"}, {"seconds", 2}}, base::JsonObject{{"block", "cc.slow"}, {"pct", 0.4}, {"seconds", 2}}}, 8,
            c()))},
        {base::toJson(targeted("a", {base::JsonObject{{"block", "cc.root"}, {"seconds", 2}}}, 8, c())),
         base::toJson(targeted("b", {base::JsonObject{{"block", "cc.slow"}, {"pct", 0.4}, {"seconds", 2}}}, 8, c()))},
        "root and slow", aug);
  }
  // Two charges against two Programs with one charge at half the rate each.
  cmp({base::toJson(targeted("a", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}}, 8, {{"charges", time(10, 2)}}))},
      {base::toJson(targeted("a", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}}, 8, {{"charges", time(20)}})),
       base::toJson(targeted("b", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}}, 8, {{"charges", time(20)}}))},
      "charges of a stun");
  // Siege damage, as one Program and as two.
  const auto siege = [&](std::string id, double amount) {
    return aimedAt(id, {base::JsonObject{{"block", "dmg.direct"}, {"amount", amount}}}, {"operative", "structure"});
  };
  cmp({siege("a", 200)}, {siege("a", 100), siege("b", 100)}, "siege damage");
  // A cost in Credits cannot be moved to where it discounts more: it belongs to the Program that has it.
  const auto paid = [&](std::string id, double amount, double credits) {
    const auto extra = c().clone();
    extra.set("cost", base::JsonObject{{"block", "res.cost"}, {"credits", credits}});
    return base::toJson(targeted(id, {base::JsonObject{{"block", "dmg.direct"}, {"amount", amount}}}, 8, extra));
  };
  cmp({paid("a", 300, 2000)}, {paid("a", 290, 0), paid("b", 10, 2000)}, "credit cost on a token Program");
  // A self-silence earns nothing by being moved to its own Program.
  const base::JsonObject quiet{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.silence"}, {"seconds", 5}}}}};
  cmp({base::toJson(active("a", {base::JsonObject{{"block", "del.target_enemy"}, {"range", 8}, {"effects", base::JsonArray{HIT_50()}}}, quiet}, c())),
       base::toJson(targeted("o", {HIT_50()}, 8, c()))},
      {base::toJson(targeted("a", {HIT_50()}, 8, c())),
       base::toJson(active("b", {base::JsonObject{{"block", "def.heal"}, {"amount", 1}}, quiet}, c())),
       base::toJson(targeted("o", {HIT_50()}, 8, c()))},
      "silence in a Program of its own");
}

CL_TEST("pricing: a rebuild of equal value costs nothing with the new terms in the build") {
  const auto s = scene();
  const auto p = s->world->players[0];
  const auto spawn = s->ctx->bases[p->team]->spawns[p->slot];
  const auto e = operative(s, 0);
  e->x = spawn->x;
  e->y = spawn->y;
  p->credits = 100000;
  const auto extra = c().clone();
  extra.set("cost", base::JsonObject{{"block", "res.cost"}, {"credits", 30}, {"bandwidth", 20}});
  const auto stun = base::toJson(targeted(
      "stun", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1.2}}, base::JsonObject{{"block", "dmg.direct"}, {"amount", 80}}}, 8, extra));
  const auto siege = aimedAt("siege", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 120}}}, {"operative", "drone", "structure"});
  const auto hush =
      base::toJson(active("hush",
                          {base::JsonObject{{"block", "del.target_enemy"},
                                            {"range", 8},
                                            {"effects", base::JsonArray{base::JsonObject{{"block", "cc.silence"}, {"seconds", 2}},
                                                                        base::JsonObject{{"block", "st.vulnerable"}, {"pct", 0.3}, {"seconds", 3}}}}},
                           base::JsonObject{{"block", "del.self"},
                                            {"effects", base::JsonArray{base::JsonObject{{"block", "cc.root"}, {"seconds", 1}},
                                                                        base::JsonObject{{"block", "vis.reveal"}, {"seconds", 4}}}}}},
                          c()));
  const base::JsonObject build{{"augments", base::JsonObject{{"weapon", 2}, {"fireRate", 1}}},
                               {"programs", base::JsonArray{stun, siege, hush, daemon("d", {"operative", "structure"})}}};
  const double value = buildPrice(s->ctx, build);
  const auto first = commitBuild(s->ctx, s->world, 0, build);
  test::deepEqual(base::JsonArray{first->ok, first->cost}, base::JsonArray{true, value});
  // The same value in another shape: other ids, another order.
  const auto h2 = hush.asObject().clone();
  h2.set("id", "h2");
  const auto s2 = siege.asObject().clone();
  s2.set("id", "s2");
  const auto t2 = stun.asObject().clone();
  t2.set("id", "t2");
  const base::JsonObject renamed{{"augments", base::JsonObject{{"fireRate", 1}, {"weapon", 2}}},
                                 {"programs", base::JsonArray{daemon("x", {"operative", "structure"}).asObject().clone(), h2, s2, t2}}};
  test::equal(buildPrice(s->ctx, renamed), value);
  const auto second = commitBuild(s->ctx, s->world, 0, renamed);
  test::deepEqual(base::JsonArray{second->ok, second->cost}, base::JsonArray{true, 0});
  // And back again.
  test::equal(commitBuild(s->ctx, s->world, 0, build)->cost, 0);
}

CL_TEST("pricing: recharge by hits counts basic attacks for the measured share and Program hits on top") {
  const auto uses = [&](base::Json source, base::Record<double> aug = {}) {
    return price(
               {base::toJson(targeted("z", {HIT_50()}, 10,
                                      {{"charges", base::JsonObject{{"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{source}}}}}))},
               aug)
        ->programs[0]
        ->usesPerMinute;
  };
  const auto near = [&](double a, double b) {
    return base::abs(a - b) < 1e-6;
  };
  // 60 attacks per minute, 8 % of them on Operatives, 4 hits per charge.
  test::ok(near(uses(base::JsonObject{{"block", "rch.hit"}, {"count", 4}, {"classes", base::JsonArray{"enemyOperative"}}, {"with", "attack"}}),
                (60 * 0.08) / 4));
  test::ok(
      near(uses(base::JsonObject{{"block", "rch.hit"}, {"count", 4}, {"classes", base::JsonArray{"enemyOperative"}}, {"with", "program"}}), 6.0 / 4),
      "Program hits: the measured most per minute");
  test::ok(near(uses(base::JsonObject{{"block", "rch.hit"}, {"count", 4}, {"classes", base::JsonArray{"enemyOperative"}}, {"with", "any"}}),
                (60 * 0.08 + 6) / 4));
  test::ok(uses(base::JsonObject{{"block", "rch.hit"}, {"count", 4}, {"classes", base::JsonArray{"enemyOperative"}}, {"with", "attack"}},
                {{"fireRate", 5}}) > (60 * 0.08) / 4,
           "attacks follow the purchased fire rate");
  // Time stays the most expensive source: an event source that fills as fast in the best case is priced lower.
  const double byTime = total({base::toJson(targeted("z", {HIT_50()}, 10, {{"charges", time(10)}}))});
  const double byHits = total({base::toJson(targeted(
      "z", {HIT_50()}, 10,
      {{"charges",
        base::JsonObject{
            {"block", "act.charges"},
            {"max", 1},
            {"sources", base::JsonArray{base::JsonObject{
                            {"block", "rch.hit"}, {"count", 10}, {"classes", base::JsonArray{"enemyOperative"}}, {"with", "attack"}}}}}}}))});
  test::ok(byHits < byTime, base::cat(byHits, " against ", byTime));
}

CL_TEST("pricing: in a mode with teams, control also counts what the allies land on a held target") {
  const auto balance = loadBalance();
  const base::JsonObject stun{
      {"augments", base::JsonObject{}},
      {"programs", base::JsonArray{base::toJson(targeted("stun", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1.5}}}, 8, c()))}}};
  const base::JsonObject nuke{
      {"augments", base::JsonObject{}},
      {"programs", base::JsonArray{base::toJson(targeted("nuke", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 200}}}, 8, c()))}}};
  const auto duel = createPreview(balance, DEFAULT_PRICING(), 3);
  const auto team = createPreview(balance, DEFAULT_PRICING(), 3, 4);
  test::equal(createPreview(balance, DEFAULT_PRICING(), 3, 1)->price(stun), duel->price(stun), "without a team size the price is that of a duel");
  test::ok(team->price(stun) > duel->price(stun) + 50, base::cat(team->price(stun), " against ", duel->price(stun)));
  test::equal(team->price(nuke), duel->price(nuke), "what holds nobody does not depend on the team");
  // Three allies at allyFollowUp damage per second, weighted by controlEnables and targetedPremium.
  const auto kc = DEFAULT_PRICING()->coefficients;
  const double g = kc["fightsPerMinute"]->value + kc["fightShare"]->value * 6;
  const double expectedAlly =
      kc["creditsPerValue"]->value * g * 1.5 * kc["targetedPremium"]->value * 3 * kc["allyFollowUp"]->value * kc["controlEnables"]->value;
  test::ok(base::abs(team->price(stun) - duel->price(stun) - expectedAlly) <= 3);
}

CL_TEST("pricing: heals and shields are worth more on an armoured build, and a heal counts out of fights too") {
  const auto heal = base::toJson(active("h", {base::JsonObject{{"block", "def.heal"}, {"amount", 150}}}, c()));
  const auto shield = base::toJson(active("s", {base::JsonObject{{"block", "def.shield"}, {"amount", 150}, {"seconds", 4}}}, c()));
  for (const auto& p : base::JsonArray{heal, shield}) {
    const double cross = total({p}, {{"plating", 6}}) - total({}, {{"plating", 6}}) - total({p});
    test::ok(cross > 20, base::cat("Plating makes it dearer: ", cross));
    test::ok(base::abs(total({p}, {{"weapon", 3}}) - total({}, {{"weapon", 3}}) - total({p})) <= 1, "weapons do not");
  }
  // In either order of purchase the build costs the same.
  test::equal(total({heal, shield}, {{"plating", 4}, {"integrity", 2}}), total({shield, heal}, {{"integrity", 2}, {"plating", 4}}));
  // Both heals and shields count a share of all uses per minute (`healUseShare` / `shieldUseShare`) beyond fight uses.
  const double g10 = DEFAULT_PRICING()->coefficients["fightsPerMinute"]->value + DEFAULT_PRICING()->coefficients["fightShare"]->value * 6;
  const double hShare = DEFAULT_PRICING()->coefficients["healUseShare"]->value;
  const double sShare = DEFAULT_PRICING()->coefficients["shieldUseShare"]->value;
  const double hVal = DEFAULT_PRICING()->coefficients["healValue"]->value;
  const double sVal = DEFAULT_PRICING()->coefficients["shieldValue"]->value;
  const double shieldTail = 1 + (0.18 * (4 - 3)) / (4 + 3);
  const double ratio = lineCredits(price({heal}), "h", "def.heal") / lineCredits(price({shield}), "s", "def.shield");
  const double expected = (hVal * base::max(g10, 6 * hShare)) / (sVal * base::max(g10, 6 * sShare) * shieldTail);
  test::ok(base::abs(ratio - expected) < 0.02, base::cat(ratio, " vs ", expected));
  // Split in two halves: not cheaper.
  const auto half = [&](std::string id) {
    return base::toJson(active(id, {base::JsonObject{{"block", "def.heal"}, {"amount", 75}}}, c()));
  };
  test::ok(total({half("a"), half("b")}, {{"plating", 6}}) >= total({heal}, {{"plating", 6}}) - 1);
}

}  // namespace cl::sim
