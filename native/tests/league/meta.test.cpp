// The parts of the yardstick of balance round 2 that need no match: families, orders, tables and mixtures, and
// the procedure itself on a league that is made up (meta/loop.ts with pools that answer from a hidden strength).
#include "base/inexact.h"
#include "base/test.h"
#include "bots/builds.h"
#include "league/content.h"
#include "league/host.h"
#include "league/meta/family.h"
#include "league/meta/loop.h"
#include "league/meta/luaPool.h"
#include "league/meta/matrix.h"
#include "league/meta/orders.h"
#include "league/meta/playstyles.h"
#include "league/meta/search.h"
#include "league/scriptLeague.h"
#include "league/search/jobs.h"
#include "league/search/pool.h"
#include "league/search/setup.h"
#include "sim/math/prng.h"
#include "sim/programs/types.h"

namespace cl::league {

static base::Ref<sim::ProgramDef> programOf(std::string build, std::string id);
static base::Ref<MatchRecord> record(std::string a, std::string b, double seed, base::Null<std::string> winner);
static double coin(std::string a, std::string b, double seed);

// Every Augment of the balance data: the order search may put any of them into a cycle.
static base::Array<std::string> AUGMENTS() {
  static thread_local const auto value = loadContent("backstreet", "1v1")->balance->augments.keys();
  return value;
}

static base::Ref<sim::ProgramDef> programOf(std::string build, std::string id) {
  for (const auto& step : bots::BUILDS()[build]->opening) {
    if (auto s = step.tryAs<bots::StepProgram>(); s && s->program->id == id) return s->program;
    if (auto s = step.tryAs<bots::StepReplace>(); s && s->program->id == id) return s->program;
  }
  throw base::Error(base::cat("no Program ", id, " in ", build));
}

CL_TEST("family: a Program's kinds follow from its blocks") {
  test::deepEqual(programKinds(programOf("poke", "needle")), base::Array<Kind>{Kind::skillshot});
  test::deepEqual(programKinds(programOf("burst", "lock")), base::Array<Kind>{Kind::targeted_control});
  test::deepEqual(programKinds(programOf("burst", "spike")), base::Array<Kind>{Kind::targeted_damage});
  test::deepEqual(programKinds(programOf("onhit", "sting")), base::Array<Kind>{Kind::on_hit});
  test::deepEqual(programKinds(programOf("onhit", "quicken")), base::Array<Kind>{Kind::on_hit});
  test::deepEqual(programKinds(programOf("zone", "mire")), base::Array<Kind>{Kind::zone},
                  "the circle that places a zone does not make it a skillshot");
  test::deepEqual(programKinds(programOf("zone", "pulse")), base::Array<Kind>{Kind::skillshot}, "an area around the owner can be left");
  test::deepEqual(programKinds(programOf("tank", "bulwark")), base::Array<Kind>{Kind::sustain});
  test::deepEqual(programKinds(programOf("tank", "patch")), base::Array<Kind>{Kind::sustain});
  test::ok(programKinds(programOf("assassin", "slip")).includes(Kind::mobility));
  test::deepEqual(programKinds(bots::UPLINK()), base::Array<Kind>{});
  test::equal(isUplink(bots::UPLINK()), true);
  test::equal(isUplink(programOf("poke", "needle")), false);
  // A shot that damages structures is siege as well; a zone on structures likewise.
  const auto ram = base::make<sim::ProgramDef>(
      {.id = "r",
       .root = base::Json::parse(
           R"({"block":"act.active","do":[{"block":"del.line","range":10,"width":1,"speed":20,"affects":["structure"],"onHit":[{"block":"dmg.direct","amount":100}]}]})")});
  test::deepEqual(programKinds(ram), base::Array<Kind>{Kind::skillshot, Kind::siege});
}

CL_TEST("family: a build's family is where its Program Credits go; Augments alone are their own family") {
  const auto preview = previewFor("backstreet", "1v1");
  test::equal(familyOfSpec(preview, bots::BUILDS()["poke"])->key, "skillshot");
  test::equal(familyOfSpec(preview, bots::BUILDS()["zone"])->kinds[0], Kind::zone);
  test::equal(familyOfSpec(preview, bots::BUILDS()["onhit"])->key, "on-hit");
  test::equal(familyOfSpec(preview, bots::BUILDS()["tank"])->key, "sustain");
  test::equal(familyOfSpec(preview, bots::BUILDS()["augments"])->key, "few or no Programs");
  test::ok(familyOfSpec(preview, bots::BUILDS()["burst"])->kinds.includes(Kind::targeted_control));
  // The Uplink alone is no Program build, and a build that is nearly all Augments is none either.
  test::equal(familyOf(preview, base::make<FamilyOfBuild>({.augments = {{"weapon", 4}, {"integrity", 4}}, .programs = {bots::UPLINK()}}))->key,
              "few or no Programs");
  const auto mostly = familyOf(preview, base::make<FamilyOfBuild>({.augments = {{"weapon", 12}, {"integrity", 12}, {"plating", 10}},
                                                                   .programs = {programOf("onhit", "sting")}}));
  test::equal(mostly->key, "few or no Programs", base::cat("Program share ", mostly->programShare));
  // What a build owns at a budget: early it is the first purchases only.
  const auto early = ownedAt(preview, bots::BUILDS()["poke"], 700);
  test::ok(early->price <= 700 && early->programs.length() >= 1);
  const auto late = ownedAt(preview, bots::BUILDS()["poke"], 6000);
  test::ok(late->price > 4500 && late->price <= 6000, base::cat("the cycle goes on to the budget: ", late->price));
  test::equal(familyAt(preview, bots::BUILDS()["poke"], 6000)->kinds[0], Kind::skillshot);
  const auto common = commonPurchases(preview, {bots::BUILDS()["poke"], bots::BUILDS()["zone"], bots::BUILDS()["burst"]}, 6000);
  test::ok(common->augments.get("compute").orElse(0) >= 1 && common->augments.get("integrity").orElse(0) >= 1, "all three buy Compute and Integrity");
  test::deepEqual(commonPurchases(preview, {bots::BUILDS()["poke"], bots::BUILDS()["augments"]}, 6000)->kinds, base::Array<Kind>{});
}

CL_TEST("playstyles: every example script's kit is read from Lua, and its hand-written order is a legal order of it") {
  const auto kits = loadKits();
  const auto preview = previewFor("backstreet", "1v1");
  for (const auto& name : PLAYSTYLES()) {
    test::deepEqual(orderProblems(HAND_ORDERS()[name], kits[name], AUGMENTS()), base::Array<std::string>{}, name);
    const auto spec = specOf(name, HAND_ORDERS()[name], kits[name]);
    test::ok(preview->price(base::toJson(openingBuild(spec->opening))) >= 0, base::cat(name, ": the opening is a legal build"));
    for (const auto& id : kits[name].keys())
      test::ok(preview->validate(base::toJson(kits[name][id]))->program != base::none, base::cat(name, ".", id, " compiles"));
  }
  const auto shipped = readOrderFile();
  for (const auto& [map, mode] : base::Array<std::tuple<std::string, std::string>>{{"backstreet", "1v1"}, {"district", "4v4"}}) {
    const auto content = loadContent(map, mode);
    const auto prices = previewFor(map, mode);
    for (const auto& name : PLAYSTYLES()) {
      const auto order = orderFor(shipped, content->mode->teamSize, name);
      test::deepEqual(orderProblems(order, kits[name], AUGMENTS()), base::Array<std::string>{}, base::cat(mode, " ", name));
      const auto opening = specOf(name, order, kits[name])->opening;
      for (double i = 1; i <= opening.length(); i++) {
        const double price = prices->price(base::toJson(openingBuild(opening.slice(0, i))));
        test::ok(price >= 0, base::cat(mode, " ", name, " has an invalid opening at step ", i));
        if (i == 1) test::ok(price <= content->balance->credits->start, base::cat(mode, " ", name, " first purchase costs ", price, " CR"));
      }
    }
  }
  test::deepEqual(kits["needle"].keys().sort(), base::Array<std::string>{"bodkin", "lance", "needle"});
  test::deepEqual(kits["ghost"].keys(), base::Array<std::string>{});
  // The ported scripts carry the Programs of their TypeScript models.
  const auto same = [&](base::Ref<sim::ProgramDef> a, base::Ref<sim::ProgramDef> b) {
    const auto pa = preview->validate(base::toJson(a))->program;
    const auto pb = preview->validate(base::toJson(b))->program;
    return pa && pb ? pa->key == pb->key : !pa && !pb;
  };
  test::ok(same(kits["needle"]["needle"], programOf("poke", "needle")));
  test::ok(same(kits["mire"]["mire"], programOf("zone", "mire")));
  // An order as a build: the Uplink second, an upgrade as a swap with its moment.
  const auto spec = specOf("needle", HAND_ORDERS()["needle"], kits["needle"]);
  const auto step = spec->opening[1];
  test::equal(step.is<bots::StepProgram>()   ? base::Json(step.as<bots::StepProgram>()->program->id)
              : step.is<bots::StepReplace>() ? base::Json(step.as<bots::StepReplace>()->program->id)
                                             : base::Json(false),
              "uplink");
  const auto swap = spec->opening.find([&](bots::Step s) { return s.is<bots::StepReplace>(); });
  test::ok(swap && swap->is<bots::StepReplace>() && swap->as<bots::StepReplace>()->replace == "needle" &&
           swap->as<bots::StepReplace>()->program->id == "bodkin" && swap->as<bots::StepReplace>()->at == 7000);
  test::equal(specOf("ghost", HAND_ORDERS()["ghost"], kits["ghost"])->uplink, base::none, "an order of Augments alone buys no Uplink");
  test::deepEqual(withUplink({base::make<OrderStepProgram>({"a"}), base::make<OrderStepAugment>({"weapon"})}),
                  base::Array<OrderStep>{base::make<OrderStepProgram>({"a"}), base::make<OrderStepProgram>({"uplink"}),
                                         base::make<OrderStepAugment>({"weapon"})});
}

CL_TEST("orders: every change gives a legal order of the script's space, and repair is idempotent") {
  const auto kits = loadKits();
  const auto rng = sim::createPrng(5);
  for (const auto& name : PLAYSTYLES()) {
    const auto space = spaceOf(name, AUGMENTS());
    auto order = repairOrder(HAND_ORDERS()[name], space);
    test::equal(orderKey(order), orderKey(repairOrder(order, space)));
    const base::Set<std::string> seen;
    for (double i = 0; i < 300; i++) {
      order = mutateOrder(rng, order, space);
      seen.add(orderKey(order));
      test::deepEqual(orderProblems(order, kits[name], AUGMENTS()), base::Array<std::string>{}, base::cat(name, " after ", i + 1, " changes"));
      const auto bought =
          order->opening.filter([&](OrderStep s) { return !s.is<OrderStepAugment>() && !s.is<OrderStepReplace>(); }).map([&](OrderStep s) {
            return s.is<OrderStepProgram>() ? s.as<OrderStepProgram>()->program : "";
          });
      test::deepEqual(bought.slice().sort(), space->programs.slice().sort(), base::cat(name, ": every Program of the kit exactly once"));
      test::ok(order->opening.filter([&](OrderStep s) { return s.is<OrderStepAugment>(); }).length() <= MAX_OPENING_AUGMENTS);
      test::ok(order->cycle.length() >= MIN_CYCLE && order->cycle.length() <= MAX_CYCLE);
      test::equal(orderKey(order), orderKey(repairOrder(order, space)));
    }
    test::ok(seen.size() > 100, base::cat(name, ": the changes reach many orders (", seen.size(), ")"));
  }
  // Repair: a Program bought twice, an unknown Augment, an upgrade before its Program, an empty cycle.
  const auto space = spaceOf("needle", AUGMENTS());
  const auto fixed =
      repairOrder(base::make<Order>({.opening = {base::make<OrderStepReplace>({"needle", "bodkin", 5000}), base::make<OrderStepProgram>({"lance"}),
                                                 base::make<OrderStepAugment>({"nonsense"}), base::make<OrderStepProgram>({"lance"})},
                                     .cycle = {}}),
                  space);
  test::deepEqual(fixed->opening, base::Array<OrderStep>{base::make<OrderStepProgram>({"lance"}), base::make<OrderStepProgram>({"needle"}),
                                                         base::make<OrderStepReplace>({"needle", "bodkin", 5000})});
  test::ok(fixed->cycle.length() >= MIN_CYCLE);
}

CL_TEST("orders: the Lua module is made from the order file, and the file in the repository is in step with it") {
  const auto lua = ordersLua(base::make<OrderFile>(
      {.note = "",
       .madeFor = {},
       .orders = {{"1",
                   {{"needle", base::make<Order>({.opening = {base::make<OrderStepProgram>({"needle"}), base::make<OrderStepAugment>({"compute"}),
                                                              base::make<OrderStepReplace>({"needle", "bodkin", 7000})},
                                                  .cycle = {"compute", "integrity"}})}}}}}));
  test::match(lua, R"(\["1"\] = \{)");
  test::match(lua, R"(needle = \{)");
  test::match(
      lua,
      R"(\{ program = "needle" \},\n\s+\{ program = "uplink" \},\n\s+\{ augment = "compute" \},\n\s+\{ replace = "needle", program = "bodkin", at = 7000 \})");
  test::match(lua, R"(cycle = \{ "compute", "integrity" \})");
  const auto file = joinPath(CONTENT_DIR(), "scripts", "orders.json");
  if (base::fileExists(file))
    test::equal(base::readTextFile(joinPath(CONTENT_DIR(), "scripts", "common", "orders.lua")), ordersLua(readOrderFile()),
                "run `npm run orders -- --write` or regenerate common/orders.lua");
}

static base::Ref<MatchRecord> record(std::string a, std::string b, double seed, base::Null<std::string> winner) {
  return base::make<MatchRecord>(
      {{a, b, seed}, "backstreet", "1v1", winner != base::none, winner, 12, base::none, base::none, {}, base::none, 1, 0, 0, 2, 100, 0, 0, 0, {0, 0},
       {0, 0},       {0, 0},       {0, 0}});
}

CL_TEST("table and mixture: wins by side, halves for matches without a winner, and rates against a mixture") {
  const auto cells = tableOf({"x", "y", "z"}, {record("x", "y", 1, "A"), record("y", "x", 1, "A"), record("x", "y", 2, "A"),
                                               record("y", "x", 2, base::none), record("x", "z", 1, "B"), record("q", "x", 1, "A")});
  test::deepEqual(cells[0][1], base::make<Cell>({4, 2.5}));
  test::deepEqual(cells[1][0], base::make<Cell>({4, 1.5}));
  test::deepEqual(cells[0][2], base::make<Cell>({1, 0}));
  test::deepEqual(cells[1][2], base::make<Cell>({0, 0}));
  const auto rates = ratesOf(cells);
  test::equal(rates[0][1], 0.625);
  test::equal(rates[1][2], 0.5, "a pair that never met counts as even");
  test::equal(rates[2][2], 0.5);
  // A candidate against a mixture: the weighted mean of its rates, opponents without a match left out.
  const auto r = rateAgainstMixture({base::make<Cell>({10, 8}), base::make<Cell>({10, 4}), base::make<Cell>({0, 0})}, {0.5, 0.25, 0.25});
  test::ok(base::abs(r->rate - (0.8 * 0.5 + 0.4 * 0.25) / 0.75) < 1e-12);
  test::ok(r->low < r->rate && r->high > r->rate && r->games == 20);
  const auto sure = rateAgainstMixture({base::make<Cell>({1000, 800})}, {1});
  test::ok(sure->high - sure->low < 0.06, "more matches, a narrower interval");
  const auto t = emptyTally(2);
  t->games = {10, 10};
  t->wins = {8, 4};
  test::ok(base::abs(weightedRate(t, {2, 1})->rate - (0.8 * 2 + 0.4) / 3) < 1e-12);
}

CL_TEST("mixture: rock, paper, scissors measured with noise has three carriers; drawing the table again is repeatable") {
  const double n = 40;
  const auto cell = [&](double wins) {
    return base::make<Cell>({.games = n, .wins = wins});
  };
  // Each beats the next 30 of 40; a fourth loses 30 of 40 to all three.
  const base::Array<base::Array<base::Ref<Cell>>> cells = {
      {cell(0), cell(30), cell(10), cell(30)},
      {cell(10), cell(0), cell(30), cell(30)},
      {cell(30), cell(10), cell(0), cell(30)},
      {cell(10), cell(10), cell(10), cell(0)},
  };
  for (double i = 0; i < 4; i++) cells[i].set(i, base::make<Cell>({0, 0}));
  const auto m = mixtureOf(cells, sim::createPrng(3), 200);
  for (double i = 0; i < 3; i++) test::ok(base::abs(m->weights[i] - 1.0 / 3) < 1e-9);
  test::ok(m->weights[3] < 1e-9);
  test::ok(base::abs(m->against[0] - 0.5) < 1e-9 && m->against[3] < 0.3);
  for (double i = 0; i < 3; i++) {
    test::ok(m->present[i] > 0.95, base::cat("carrier ", i, " is in nearly every table drawn again: ", m->present[i]));
    test::ok(m->low[i] > 0.15 && m->high[i] < 0.55, base::cat("its weight stays near a third: ", m->low[i], " to ", m->high[i]));
  }
  test::ok(m->present[3] < 0.02);
  test::ok(m->bestAgainst->median >= 0.5 && m->bestAgainst->high < 0.62, "on tables drawn again the measured mixture is beaten by little");
  const auto again = mixtureOf(cells, sim::createPrng(3), 200);
  test::deepEqual(again->mean, m->mean, "seeded: the same numbers again");
  const auto a = resample(cells, sim::createPrng(9));
  for (double i = 0; i < 4; i++)
    for (double j = 0; j < 4; j++)
      if (i != j) test::equal(a[i][j]->wins + a[j][i]->wins, n);
}

// ---- the procedure on a league that is made up -------------------------------------------------------------

/** A deterministic coin for a pairing: a hash of the names and the seed in [0, 1). */
static double coin(std::string a, std::string b, double seed) {
  double h = 2166136261;
  const auto text = base::cat(a, "|", b, "|", seed);
  for (double i = 0; i < base::length(text); i++) h = base::imul(base::bitXor(h, base::charCodeAt(text, i)), 16777619);
  return base::mod(base::ushr(h, 0), 100000) / 100000;
}

namespace {
class LuaObject : public LuaPool {
 public:
  LuaObject(base::Cell<double> luaPlayed, base::Fn<double(base::Opt<base::Ref<bots::BuildSpec>>, std::string)> strengthOf,
            base::Fn<double(double, double)> p)
      : luaPlayed(luaPlayed), strengthOf(strengthOf), p(p) {
    processes = 0;
    stats = base::make<LuaPoolStats>({0, 0, 0, 0});
  }
  base::Array<base::Ref<MatchRecord>> run(base::Array<base::Ref<LuaJob>> jobs, BuildBook book, base::Opt<base::Fn<void(double, double)>>) override {
    luaPlayed.set(luaPlayed.get() + jobs.length());
    return jobs.map([&](base::Ref<LuaJob> j) {
      const auto s = [&](std::string type) {
        return strengthOf(base::startsWith(type, "gen:") ? book.get(base::slice(type, 4)) : base::none, type);
      };
      return record(j->a, j->b, j->seed, coin(j->a, j->b, j->seed) < p(s(j->a), s(j->b)) ? "A" : "B");
    });
  }
  void close() override {}

 private:
  base::Cell<double> luaPlayed;
  base::Fn<double(base::Opt<base::Ref<bots::BuildSpec>>, std::string)> strengthOf;
  base::Fn<double(double, double)> p;
};

class TsObject : public Pool {
 public:
  TsObject(base::Fn<double(base::Opt<base::Ref<bots::BuildSpec>>, std::string)> strengthOf, base::Fn<double(double, double)> p)
      : strengthOf(strengthOf), p(p) {
    workers = 0;
    stats = base::make<PoolStats>({0, 0, 0, 0});
  }
  base::Array<base::Ref<MatchOutcome>> run(base::Array<base::Ref<MatchJob>> jobs, base::Opt<base::Fn<void(double, double)>>) override {
    return jobs.map([&](base::Ref<MatchJob> j) {
      const auto side = base::make<TeamOutcome>({.price = {}, .kills = 0, .deaths = 0, .casts = 0, .lastHits = 0, .earned = 0, .finalPrice = 0});
      const bool win = coin(j->a->name, j->b->name, j->seed) < p(strengthOf(j->a->build, j->a->name), strengthOf(j->b->build, j->b->name));
      return base::make<MatchOutcome>(
          {.winner = win ? MatchOutcomeWinner::A : MatchOutcomeWinner::B, .minutes = 10, .a = side, .b = side, .wallSeconds = 0});
    });
  }
  void close() override {}

 private:
  base::Fn<double(base::Opt<base::Ref<bots::BuildSpec>>, std::string)> strengthOf;
  base::Fn<double(double, double)> p;
};
}  // namespace

CL_TEST("procedure: on a made-up league the search's build joins the population and the next pass ends the run") {
  const auto preview = previewFor("backstreet", "1v1");
  // Hidden strengths: the scripts differ a little; a build with a zone Program is far stronger than anything
  // in the starting population, and nothing is stronger than that.
  const auto strengthOf = [](base::Opt<base::Ref<bots::BuildSpec>> build, std::string name) -> double {
    if (base::startsWith(name, "lua:bot-") || base::startsWith(name, "field-")) {
      const auto script = base::replace(base::replace(name, "lua:bot-", ""), "field-", "");
      if (base::startsWith(script, "find")) return 3;
      return PLAYSTYLES().indexOf(script) * 0.1;
    }
    if (!build) return 0;
    const bool zone = build->opening.some([&](bots::Step s) {
      if (const auto program = s.tryAs<bots::StepProgram>()) return base::includes(base::stringify(program->program), "wld.zone");
      if (const auto replace = s.tryAs<bots::StepReplace>()) return base::includes(base::stringify(replace->program), "wld.zone");
      return false;
    });
    return zone ? 3 : -1;
  };
  const auto p = [](double sa, double sb) {
    return 1 / (1 + base::inexact::exp(sb - sa));
  };
  const base::Cell<double> luaPlayed(0);
  const auto lua = base::create<LuaObject>(luaPlayed, strengthOf, p);
  const auto ts = base::create<TsObject>(strengthOf, p);
  const auto kits = loadKits();
  const auto members = PLAYSTYLES().map([&](std::string name) {
    const auto build = specOf(name, HAND_ORDERS()[name], kits[name]);
    return base::make<Member>(
        {.name = name, .type = "lua:bot-" + name, .build = build, .origin = "example script", .family = familyAt(preview, build, 4500)});
  });
  const auto search = mixtureSearchDefaults("backstreet", "1v1");
  search->generations = 2;
  search->population = 24;
  search->finalists = 6;
  const auto o = metaDefaults("backstreet", "1v1", search);
  o->passes = 3;
  o->seeds = {1, 2, 3, 4, 5, 6};
  o->bootstrapRounds = 50;
  const base::Array<std::string> lines;
  const auto result = runMeta(lua, ts, preview, members, o, [=](std::string l) { lines.push(l); });
  test::ok(result->passes.length() >= 2 && result->passes.length() <= 3);
  const auto first = result->passes[0];
  test::equal(first->members.length(), 11);
  test::ok(base::abs(first->mixture->weights.reduce([](double a, double b) { return a + b; }, 0.0) - 1) < 1e-9);
  test::equal(first->joined, "find-1", first->verdict);
  test::ok(first->confirmations[0]->verified != base::none, "the leader of the confirmation played fresh seeds");
  test::ok(first->confirmations[0]->verified->rate > 0.8, "a build with the hidden strength beats the first mixture");
  // In the second pass the find is a member, carries the mixture, and nothing beats it clearly.
  const auto second = result->passes[1];
  test::equal(second->members.length(), 12);
  test::equal(second->members[11]->type, "gen:find-1");
  test::ok(second->mixture->weights[11] > 0.9, base::cat("the strongest member carries the mixture: ", second->mixture->weights[11]));
  const auto last = result->passes[result->passes.length() - 1];
  test::equal(last->joined, base::none);
  const auto confirmation = last->confirmations[0];
  test::ok((confirmation->verified ? confirmation->verified->rate : confirmation->rate) < 0.62, last->verdict);
  test::ok(result->book.has("find-1"));
  test::equal(familyWeights(result->members, last->mixture->weights)[0]->weight > 0.9, true);
  const auto text = formatMeta(result);
  test::match(text, "Pass 1: 11 members");
  test::match(text, "find-1");
  test::match(text, "highest rate of a build the search found against the final mixture");
  test::ok(luaPlayed.get() > 0 && lines.some([&](std::string l) { return base::includes(l, "mixture"); }));
}

}  // namespace cl::league
