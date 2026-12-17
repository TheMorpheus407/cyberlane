// The whole-build transaction with Programs (v2 sections 6, 7 and 48): cost is max(0, P(new) - P(old)), booked
// atomically, only in the base or while dead, bound to a quote on request; live sustained effects reserve their
// Program's price; a rebuild does not wash away spent charges.
#include "sim/systems/transaction.h"
#include "base/test.h"
#include "sim/pricing/price.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Json charges(double seconds, double max = 1);
static base::Ref<ProgramDef> NUKE();
static base::Ref<ProgramDef> WARD();

static base::Json charges(double seconds, double max) {
  return base::JsonObject{
      {"block", "act.charges"}, {"max", max}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", seconds}}}}};
}

static base::Ref<ProgramDef> NUKE() {
  static thread_local const auto value =
      targeted("nuke", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 150}}}, 10, {{"charges", charges(20)}});
  return value;
}

static base::Ref<ProgramDef> WARD() {
  static thread_local const auto value =
      active("ward", {base::JsonObject{{"block", "def.shield"}, {"amount", 150}, {"seconds", 4}}}, {{"charges", charges(12)}});
  return value;
}

CL_TEST("transaction: Programs and Augments are bought together; the cost is the difference of two whole-build prices") {
  const auto s = scene();
  const auto p = s->world->players[0];
  p->credits = 5000;
  const auto first = base::toJson(base::make<Build>({.augments = {{"weapon", 1}}, .programs = {NUKE()}}));
  const auto q = quoteBuild(s->ctx, s->world, 0, first);
  test::ok(q->ok);
  test::equal(q->cost, buildPrice(s->ctx, first));
  test::equal(q->price, q->cost, "from an empty build the cost is the price");
  const auto done = commitBuild(s->ctx, s->world, 0, first);
  test::equal(p->credits, 5000 - q->cost);
  test::equal(done->revision, 1);
  test::deepEqual(p->build->programs.map([&](base::Ref<ProgramDef> d) { return d->id; }), base::Array<std::string>{"nuke"});
  test::equal(p->programs[0]->charges, 0, "a new Program starts empty");
  // Adding a second Program costs the difference, synergies included.
  const auto second = base::toJson(base::make<Build>({.augments = {{"weapon", 1}}, .programs = {NUKE(), WARD()}}));
  const auto q2 = quoteBuild(s->ctx, s->world, 0, second);
  test::equal(q2->cost, buildPrice(s->ctx, second) - buildPrice(s->ctx, first));
}

CL_TEST("transaction: a rebuild of equal value costs nothing, a smaller build refunds sellRefund times the drop") {
  const auto s = scene();
  const auto p = s->world->players[0];
  p->credits = 5000;
  const auto strong = base::toJson(base::make<Build>({.augments = {}, .programs = {NUKE()}}));
  commitBuild(s->ctx, s->world, 0, strong);
  const double afterFirst = p->credits;
  const double value = buildPrice(s->ctx, strong);
  // The same value in another shape: the same Program under another name.
  const auto other = base::make<ProgramDef>(*NUKE());
  other->id = "other";
  other->name = "Other";
  const auto renamed = base::toJson(base::make<Build>({.augments = {}, .programs = {other}}));
  test::equal(buildPrice(s->ctx, renamed), value);
  const auto swap = commitBuild(s->ctx, s->world, 0, renamed);
  test::deepEqual(base::Array<double>{swap->cost, swap->refund}, base::Array<double>{0, 0}, "equal value: no cost, no refund");
  test::equal(p->credits, afterFirst);
  // Down: pays back sellRefund * (P(old) - P(new)).
  const auto down = commitBuild(s->ctx, s->world, 0, base::toJson(base::make<Build>({.augments = {}, .programs = {}})));
  test::deepEqual(base::JsonArray{down->ok, down->cost, down->refund}, base::JsonArray{true, 0, value});
  test::equal(p->credits, 5000, "full refund at sellRefund 1.0");
  test::equal(p->spent, 0);
  test::equal(p->price, 0);
  // Up again: costs the full price again, bringing credits back to 5000 - value.
  const auto up = commitBuild(s->ctx, s->world, 0, strong);
  test::deepEqual(base::Array<double>{up->cost, up->refund}, base::Array<double>{value, 0});
  test::equal(p->credits, 5000 - value);
  test::equal(p->spent, value);
  // Partial refund rate in balance overrides works symmetrically and never creates Credits out of thin air.
  const auto half = scene(base::make<SceneOptions>({.balance = base::JsonObject{{"credits", base::JsonObject{{"sellRefund", 0.5}}}}}));
  const auto hp = half->world->players[0];
  hp->credits = 5000;
  commitBuild(half->ctx, half->world, 0, strong);
  const auto halfDown = commitBuild(half->ctx, half->world, 0, base::toJson(base::make<Build>({.augments = {}, .programs = {}})));
  test::equal(halfDown->refund, base::floor(0.5 * value));
  test::equal(hp->credits, 5000 - value + base::floor(0.5 * value));
  test::equal(hp->spent, value - base::floor(0.5 * value));
}

CL_TEST("transaction: a bound commit checks quote.refund and live empowered attacks reserve their Program") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto p = s->world->players[A];
  const auto emp = active("emp", {base::JsonObject{{"block", "del.attack"},
                                                   {"count", 2},
                                                   {"window", 6},
                                                   {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 80}}}}}});
  equip(s, A, {emp});
  const double empPrice = total({base::toJson(emp)});
  cast(s, A, "emp", base::make<CastOptions>({}), 1);
  place(s, a, 6, 18);
  test::deepEqual(retainedPrograms(s->world, A, {}).map([&](base::Ref<CompiledProgram> x) { return x->id; }), base::Array<std::string>{"emp"},
                  "live empower reserves its Program");
  const auto whileLit = quoteBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {}, .programs = {}})));
  test::deepEqual(base::Array<double>{whileLit->cost, whileLit->refund, whileLit->price}, base::Array<double>{0, 0, empPrice},
                  "cannot sell empowered buff for a refund");
  // Bound commit refuses a wrong expected refund.
  run(s, 30 * 7);
  const auto ready = quoteBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {}, .programs = {}})));
  test::equal(ready->refund, empPrice);
  test::equal(commitBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {}, .programs = {}})),
                          base::make<QuoteRef>({.revision = ready->revision, .cost = 0}))
                  ->reason,
              "priceChanged");
  test::equal(commitBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {}, .programs = {}})),
                          base::make<QuoteRef>({.revision = ready->revision, .cost = 0, .refund = empPrice + 1}))
                  ->reason,
              "priceChanged");
  const auto sold = commitBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {}, .programs = {}})),
                                base::make<QuoteRef>({.revision = ready->revision, .cost = 0, .refund = empPrice}));
  test::deepEqual(base::JsonArray{sold->ok, sold->refund}, base::JsonArray{true, empPrice});
  test::equal(p->programs.length(), 0);
}

CL_TEST("transaction: upgrading a locked Program with a live shield only charges the incremental price") {
  const auto s = scene(base::make<SceneOptions>({.balance = base::JsonObject{{"credits", base::JsonObject{{"usedProgramLockSeconds", 45}}}}}));
  equip(s, A, {WARD()});
  cast(s, A, "ward", base::make<CastOptions>({}), 1);
  test::deepEqual(retainedPrograms(s->world, A, {}).map([&](base::Ref<CompiledProgram> p) { return p->id; }), base::Array<std::string>{"ward"});
  const auto upgrade = active("ward", {base::JsonObject{{"block", "def.shield"}, {"amount", 175}, {"seconds", 4}}}, {{"charges", charges(12)}});
  const auto build = base::toJson(base::make<Build>({.augments = {}, .programs = {upgrade}}));
  const double delta = buildPrice(s->ctx, build) - buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {}, .programs = {WARD()}})));
  const auto player = s->world->players[A];
  player->credits = delta;
  const auto result = commitBuild(s->ctx, s->world, A, build, base::make<QuoteRef>({.revision = player->revision, .cost = delta}));
  test::ok(result->ok, result->reason.orElse("the purchase went through"));
  test::equal(player->credits, 0);
  test::equal(currentPrice(s->ctx, s->world, A)->total, result->price);
  test::equal(quoteBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {}, .programs = {}})))->reason, "programSellLocked");
}

CL_TEST("transaction: all or nothing: an invalid Program refuses the whole build and names every reason") {
  const auto s = scene();
  const auto p = s->world->players[0];
  p->credits = 5000;
  commitBuild(s->ctx, s->world, 0, base::toJson(base::make<Build>({.augments = {{"weapon", 1}}, .programs = {NUKE()}})));
  const auto before = base::stringify(base::JsonArray{p->credits, p->spent, base::toJson(p->build), p->revision, p->programs.length()});
  const auto broken = base::toJson(base::make<Build>(
      {.augments = {{"weapon", 3}, {"integrity", 2}},
       .programs = {NUKE(),
                    active("bad", {base::JsonObject{
                                      {"block", "del.line"}, {"range", 12}, {"width", 1}, {"speed", 999}, {"onHit", base::JsonArray{HIT_50()}}}})}}));
  const auto q = commitBuild(s->ctx, s->world, 0, broken);
  test::deepEqual(base::JsonArray{q->ok, base::toJson(q->reason), q->cost}, base::JsonArray{false, "invalidProgram", 0});
  test::match(q->errors.join("\n"), R"(Program "bad": root\.do\[0\] \(del\.line\): "speed" must be a number between 5 and 80)");
  test::equal(base::stringify(base::JsonArray{p->credits, p->spent, base::toJson(p->build), p->revision, p->programs.length()}), before,
              "nothing changed, the valid parts included");
  p->credits = 10;
  test::equal(commitBuild(s->ctx, s->world, 0, base::toJson(base::make<Build>({.augments = {{"weapon", 1}}, .programs = {NUKE(), WARD()}})))->reason,
              "insufficientCredits");
  test::equal(p->programs.length(), 1);
}

CL_TEST("transaction: only in the own base or while dead; the refusal reaches the player with its reason") {
  const auto s = duel();
  const auto p = s->world->players[A];
  p->credits = 5000;
  send(s, A, base::make<CommandCommit>({.build = base::toJson(base::make<Build>({.augments = {}, .programs = {NUKE()}}))}));
  runUntilApplied(s);
  test::equal(privateEvents(s, A, "rejected")[0]["reason"], "notInBase");
  test::equal(p->programs.length(), 0);
  send(s, A,
       base::make<CommandCommit>(
           {.build = base::toJson(base::make<Build>(
                {.augments = {}, .programs = {base::make<ProgramDef>({.id = "x", .root = base::JsonObject{{"block", "act.nothing"}}})}}))}));
  runUntilApplied(s);
  const auto rejected = privateEvents(s, A, "rejected")[0];
  test::equal(rejected["reason"], "invalidProgram");
  test::match(base::castJson<base::Array<std::string>>(rejected["errors"]).join("\n"), R"(unknown block "act\.nothing")");
  hit(s, operative(s, A), 9999, operative(s, B));
  run(s, 1);
  send(s, A, base::make<CommandCommit>({.build = base::toJson(base::make<Build>({.augments = {}, .programs = {NUKE()}}))}));
  runUntilApplied(s);
  test::equal(p->programs.length(), 1, "a dead Operative may shop");
}

CL_TEST("transaction: a quote names the build revision; a commit bound to it is refused when either has moved") {
  const auto s = scene();
  const auto p = s->world->players[0];
  p->credits = 5000;
  const auto build = base::toJson(base::make<Build>({.augments = {}, .programs = {NUKE()}}));
  // Quote by command: the answer is a private event with cost, price and revision.
  send(s, 0, base::make<CommandQuote>({.build = build}));
  runUntilApplied(s);
  const auto quoted = privateEvents(s, 0, "quote")[0];
  test::deepEqual(base::JsonArray{quoted["ok"], quoted["cost"], quoted["revision"]}, base::JsonArray{true, buildPrice(s->ctx, build), 0});
  test::equal(p->credits >= 5000, true, "a quote books nothing");
  // Another transaction gets in between: the quote is stale.
  commitBuild(s->ctx, s->world, 0, base::toJson(base::make<Build>({.augments = {{"plating", 1}}, .programs = {}})));
  const double credits = p->credits;
  send(s, 0,
       base::make<CommandCommit>(
           {.build = build, .quote = base::make<QuoteRef>({.revision = quoted["revision"].asNumber(), .cost = quoted["cost"].asNumber()})}));
  runUntilApplied(s);
  test::equal(privateEvents(s, 0, "rejected")[0]["reason"], "staleQuote");
  const auto fresh = privateEvents(s, 0, "quote")[0];
  test::equal(fresh["revision"], 1, "the refusal comes with the current numbers");
  test::ok(p->credits - credits < 5, "nothing was charged");
  // Same revision, another price than quoted: refused as well, never charged at a different price.
  test::equal(commitBuild(s->ctx, s->world, 0, build, base::make<QuoteRef>({.revision = 1, .cost = fresh["cost"].asNumber() + 1}))->reason,
              "priceChanged");
  const auto ok = commitBuild(s->ctx, s->world, 0, build, base::make<QuoteRef>({.revision = 1, .cost = fresh["cost"].asNumber()}));
  test::deepEqual(base::JsonArray{ok->ok, ok->cost, ok->revision}, base::JsonArray{true, fresh["cost"], 2});
}

CL_TEST("transaction: a live sustained effect reserves its Program's price until it ends, and releasing pays nothing") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto p = s->world->players[A];
  equip(s, A, {WARD()});
  const double ward = total({base::toJson(WARD())});
  cast(s, A, "ward", base::make<CastOptions>({}), 1);
  test::equal(a->shield, 150);
  // Home, with the shield still up, the player swaps the Program for another one.
  place(s, a, 6, 18);
  const double nuke = total({base::toJson(NUKE())});
  p->credits = 5000;
  test::deepEqual(retainedPrograms(s->world, A, {}).map([&](base::Ref<CompiledProgram> x) { return x->id; }), base::Array<std::string>{"ward"});
  const auto sell = quoteBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {}, .programs = {}})));
  test::deepEqual(base::Array<double>{sell->cost, sell->price}, base::Array<double>{0, ward},
                  "selling it leaves the reservation: E is still worth the shield's Program");
  const auto swap = quoteBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {}, .programs = {NUKE()}})));
  test::equal(swap->cost, nuke, "the old Program still funds a live shield: the new one costs its whole price, not the difference");
  test::ok(nuke > base::max(0, nuke - ward), "without the reservation the swap would have been cheaper");
  // The same capability is not counted twice: unchanged, or under another name.
  test::equal(quoteBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {}, .programs = {WARD()}})))->cost, 0);
  const auto twin = base::make<ProgramDef>(*WARD());
  twin->id = "twin";
  test::equal(quoteBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {}, .programs = {twin}})))->cost, 0);
  commitBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {}, .programs = {NUKE()}})));
  test::equal(p->credits, 5000 - nuke);
  test::equal(currentPrice(s->ctx, s->world, A)->total, ward + nuke, "both are part of E while the shield lives");
  test::equal(p->price, nuke, "the public standing price is that of the equipped build");
  test::equal(a->shield, 150, "the shield goes on under its captured definition");
  run(s, 30 * 5);
  test::equal(a->shield, 0);
  test::equal(currentPrice(s->ctx, s->world, A)->total, nuke, "released");
  test::ok(p->credits <= 5000 - nuke + 60, "and nothing was paid out (only passive income came in)");
  // A bound commit notices that a reservation makes the price another one than a preview said.
  commitBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {}, .programs = {WARD()}})));
  recharge(s, A);
  place(s, a, 36, 17);
  cast(s, A, "ward", base::make<CastOptions>({}), 1);
  place(s, a, 6, 18);
  const double preview = base::max(0, buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {}, .programs = {NUKE()}}))) - p->price);
  const auto bound = commitBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {}, .programs = {NUKE()}})),
                                 base::make<QuoteRef>({.revision = p->revision, .cost = preview}));
  test::deepEqual(base::JsonArray{bound->ok, base::toJson(bound->reason), bound->cost}, base::JsonArray{false, "priceChanged", nuke},
                  "refused, with the real cost");
  test::equal(p->programs[0]->prog->id, "ward", "and nothing was booked");
}

CL_TEST("transaction: shots in flight, delayed effects, DoTs, and zones all reserve their Program until resolved") {
  const auto s = duel(6);
  const auto a = operative(s, A);
  const auto pool = active("pool", {base::JsonObject{{"block", "wld.zone"},
                                                     {"radius", 3},
                                                     {"seconds", 5},
                                                     {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 5}}}}}});
  const auto shot =
      active("shot", {base::JsonObject{{"block", "del.line"},
                                       {"range", 14},
                                       {"width", 1},
                                       {"speed", 8},
                                       {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.dot"}, {"amount", 30}, {"seconds", 5}}}}}});
  equip(s, A, {pool, shot});
  cast(s, A, "shot", base::make<CastOptions>({.x = 60, .y = 17}), 1);
  test::deepEqual(retainedPrograms(s->world, A, {}).map([&](base::Ref<CompiledProgram> x) { return x->id; }), base::Array<std::string>{"shot"},
                  "a shot in flight reserves its Program");
  run(s, 30);
  test::ok(s->world->statuses.some([&](base::Ref<Status> q) { return q->kind == StatusKind::dot; }), "the damage over time is on its target");
  test::deepEqual(retainedPrograms(s->world, A, {}).map([&](base::Ref<CompiledProgram> x) { return x->id; }), base::Array<std::string>{"shot"},
                  "and its DoT keeps reserving until it expires");
  run(s, 30 * 6);
  test::deepEqual(retainedPrograms(s->world, A, {}).map([&](base::Ref<CompiledProgram> x) { return x->id; }), base::Array<std::string>{},
                  "once expired, the reservation releases");
  cast(s, A, "pool", base::make<CastOptions>({}), 1);
  test::deepEqual(retainedPrograms(s->world, A, {}).map([&](base::Ref<CompiledProgram> x) { return x->id; }), base::Array<std::string>{"pool"});
  place(s, a, 6, 18);
  // Priced for the team size of the match: an area is priced for the further enemy Operatives the mode has.
  test::equal(quoteBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {}, .programs = {}})))->price,
              total({base::toJson(pool)}, {}, base::make<PriceOptions>({.teamSize = s->ctx->teamSize})));
}

CL_TEST("transaction: a rebuild does not wash away spent charges") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto slow = [&](std::string id, double amount = 150, double seconds = 60) {
    return targeted(id, {base::JsonObject{{"block", "dmg.direct"}, {"amount", amount}}}, 10, {{"charges", charges(seconds)}});
  };
  equip(s, A, {slow("ult")});
  test::equal(cast(s, A, "ult", base::make<CastOptions>({.target = b}))->reason, base::none);
  test::equal(programState(s, A, "ult")->charges, 0);
  place(s, a, 6, 18);
  const auto s0 = s->world->players[A];
  s0->credits = 100000;
  const auto tryBuild = [&](base::Array<base::Ref<ProgramDef>> programs) {
    test::ok(commitBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {}, .programs = programs})))->ok);
    return s0->programs.map([&](base::Ref<ProgramState> ps) { return ps->charges; });
  };
  // Selling and buying back, renaming, duplicating: none of it produces a ready charge.
  test::deepEqual(tryBuild({}), base::Array<double>{});
  test::deepEqual(tryBuild({slow("ult")}), base::Array<double>{0}, "bought back: empty");
  test::deepEqual(tryBuild({slow("ult2")}), base::Array<double>{0}, "renamed: empty");
  test::deepEqual(tryBuild({slow("ult2"), slow("copy")}), base::Array<double>{0, 0}, "duplicated: both empty");
  // Upgrading an effect under the same id, skeleton and charges block scales progress down by price ratio so
  // cheap stubs cannot mint pre-charged power; downgrading keeps earned progress intact.
  programState(s, A, "ult2")->fill = 0.5;
  test::deepEqual(tryBuild({slow("ult2", 400)}), base::Array<double>{0});
  const double scaledFill = programState(s, A, "ult2")->fill;
  test::ok(scaledFill > 0 && scaledFill < 0.5, base::cat("upgrade scales progress down proportionally: ", scaledFill));
  // Swapping to a different structural block resets charges and fill completely (no battery transmutation).
  programState(s, A, "ult2")->charges = 1;
  test::deepEqual(
      tryBuild({active("ult2", {base::JsonObject{{"block", "def.shield"}, {"amount", 300}, {"seconds", 4}}}, {{"charges", charges(60)}})}),
      base::Array<double>{0});
  test::equal(programState(s, A, "ult2")->fill, 0, "structural swap resets progress");
  // A changed charges block starts over: a cheap quick recharge cannot be traded in for a slow strong one.
  programState(s, A, "ult2")->charges = 1;
  test::deepEqual(tryBuild({slow("ult2", 400, 5)}), base::Array<double>{0}, "another recharge under the same id: empty");
  // An unchanged Program keeps everything, including a charge it had.
  programState(s, A, "ult2")->charges = 1;
  test::deepEqual(tryBuild({slow("ult2", 400, 5), slow("extra")}), base::Array<double>{1, 0});
  // And resources are not refilled by a transaction either.
  a->bw = 40;
  commitBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {{"bandwidth", 3}}, .programs = {}})));
  test::equal(a->bw, 40);
}

}  // namespace cl::sim
