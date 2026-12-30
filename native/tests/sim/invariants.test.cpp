// Searching property, perturbation, soak, and fuzz tests for the engine, pricing, transaction, and runtime safety
// invariants specified in docs/rules/invariants.md (invariants a through l).
#include "base/host.h"
#include "base/test.h"
#include "sim/context.h"
#include "sim/pricing/price.h"
#include "sim/programs/api.h"
#include "sim/programs/projectiles.h"
#include "sim/programs/registry.h"
#include "sim/programs/types.h"
#include "sim/programs/uptime.h"
#include "sim/programs/validate.h"
#include "sim/programs/zones.h"
#include "sim/shop/index.h"
#include "sim/shop/offers.h"
#include "sim/systems/commands.h"
#include "sim/systems/drones.h"
#include "sim/systems/hashState.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"
#include "sim/view/view.h"
#include "sim/world/grid.h"
#include "sim/world/spatial.h"
#include "sim/world/world.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Fn<double()> mulberry32(double seed);
template <class T>
static T pick(base::Fn<double()> rng, base::Array<T> items);
static double randInt(base::Fn<double()> rng, double lo, double hi);
static base::Json rchTime(double seconds, double max = 1);

/** Deterministic PRNG (mulberry32) so property tests are reproducible across runs. */
static base::Fn<double()> mulberry32(double seed) {
  const base::Cell<double> a(base::ushr(seed, 0));
  return [=] {
    a.set(base::ushr(a.get() + 0x6d2b79f5, 0));
    double t = base::imul(base::bitXor(a.get(), base::ushr(a.get(), 15)), base::bitOr(1, a.get()));
    t = base::bitXor(t + base::imul(base::bitXor(t, base::ushr(t, 7)), base::bitOr(61, t)), t);
    return base::ushr(base::bitXor(t, base::ushr(t, 14)), 0) / 4294967296.0;
  };
}

template <class T>
static T pick(base::Fn<double()> rng, base::Array<T> items) {
  return items[base::floor(rng() * items.length())];
}

static double randInt(base::Fn<double()> rng, double lo, double hi) {
  return lo + base::floor(rng() * (hi - lo + 1));
}

static base::Json rchTime(double seconds, double max) {
  return base::JsonObject{
      {"block", "act.charges"}, {"max", max}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", seconds}}}}};
}

// ---- Invariants (a) & (d): Credit conservation and complete descendant reservation ----

CL_TEST("invariant (a, d): Credit conservation across random buy/cast/wait/sell/rebuy sequences (sellRefund 1.0 and 0.7)") {
  const base::Array<base::Ref<ProgramDef>> pool = {
      base::make<ProgramDef>(
          {.id = "delay_shield",
           .root =
               base::JsonObject{
                   {"block", "act.active"},
                   {"charges", rchTime(2)},
                   {"do", base::JsonArray{base::JsonObject{
                              {"block", "del.delay"},
                              {"seconds", 0.6},
                              {"then", base::JsonArray{base::JsonObject{
                                           {"block", "del.self"},
                                           {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"},
                                                                                        {"amount", base::JsonObject{{"flat", 80}, {"compute", 0.8}}},
                                                                                        {"seconds", 3}}}}}}}}}}}}),
      base::make<ProgramDef>(
          {.id = "stick_shield",
           .root = base::JsonObject{{"block", "act.active"},
                                    {"charges", rchTime(2)},
                                    {"do", base::JsonArray{base::JsonObject{
                                               {"block", "del.line"},
                                               {"range", 14},
                                               {"width", 1},
                                               {"speed", 14},
                                               {"hit", base::JsonObject{{"block", "hit.stick"}, {"delay", 0.8}}},
                                               {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 30}}}},
                                               {"onEnd", base::JsonArray{base::JsonObject{
                                                             {"block", "del.self"},
                                                             {"effects", base::JsonArray{base::JsonObject{
                                                                             {"block", "def.shield"}, {"amount", 120}, {"seconds", 2.5}}}}}}}}}}}}),
      base::make<ProgramDef>(
          {.id = "homing_dot",
           .root = base::JsonObject{{"block", "act.active"},
                                    {"charges", rchTime(3)},
                                    {"do",
                                     base::JsonArray{base::JsonObject{
                                         {"block", "del.target_enemy"},
                                         {"range", 14},
                                         {"speed", 10},
                                         {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.dot"}, {"amount", 100}, {"seconds", 3}}}}}}}}}),
      base::make<ProgramDef>(
          {.id = "pet_snap",
           .root = base::JsonObject{{"block", "act.active"},
                                    {"charges", rchTime(4)},
                                    {"do", base::JsonArray{base::JsonObject{{"block", "wld.pet"},
                                                                            {"integrity", 200},
                                                                            {"amount", base::JsonObject{{"flat", 20}, {"compute", 0.8}}},
                                                                            {"attackRange", 4},
                                                                            {"moveSpeed", 4},
                                                                            {"aps", 1},
                                                                            {"seconds", 5}}}}}}),
      base::make<ProgramDef>(
          {.id = "zone_buff",
           .root = base::JsonObject{{"block", "act.active"},
                                    {"charges", rchTime(3)},
                                    {"do", base::JsonArray{base::JsonObject{
                                               {"block", "wld.zone"},
                                               {"radius", 4},
                                               {"seconds", 2.5},
                                               {"interval", 0.5},
                                               {"side", "ally"},
                                               {"effects", base::JsonArray{base::JsonObject{
                                                               {"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 40}, {"seconds", 3}}}}}}}}}),
      base::make<ProgramDef>(
          {.id = "standing_zone",
           .root =
               base::JsonObject{
                   {"block", "act.passive"},
                   {"standing", base::JsonArray{base::JsonObject{
                                    {"block", "wld.zone"},
                                    {"radius", 4},
                                    {"seconds", 1},
                                    {"interval", 0.5},
                                    {"side", "ally"},
                                    {"follow", true},
                                    {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 100}, {"seconds", 3}}}}}}}}}),
      base::make<ProgramDef>(
          {.id = "emp_atk",
           .root = base::JsonObject{{"block", "act.active"},
                                    {"charges", rchTime(3)},
                                    {"do", base::JsonArray{base::JsonObject{
                                               {"block", "del.attack"},
                                               {"count", 2},
                                               {"window", 4},
                                               {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 60}}}}}}}}}),
      base::make<ProgramDef>(
          {.id = "ward_eye",
           .root = base::JsonObject{{"block", "act.active"},
                                    {"charges", rchTime(4)},
                                    {"do", base::JsonArray{base::JsonObject{
                                               {"block", "vis.remote_view"}, {"range", 10}, {"vision", 8}, {"seconds", 4}, {"integrity", 100}}}}}})};
  for (const auto& sellRefund : base::Array<double>{1.0, 0.7}) {
    for (const auto& seed : base::Array<double>{101, 202, 303}) {
      const auto rng = mulberry32(seed + base::round(sellRefund * 100));
      const auto s = scene(base::make<SceneOptions>(
          {.balance = base::JsonObject{{"credits", base::JsonObject{{"sellRefund", sellRefund}}}}, .waves = false, .armedStructures = false}));
      const auto p = s->world->players[0];
      const auto opA = operative(s, 0);
      const auto opB = operative(s, 1);
      // Place enemy within range of base edge so spells/homing/skillshots can fire while A stays in base.
      place(s, opA, 14, 20);
      place(s, opB, 22, 20);
      const double startCredits = 4000;
      p->credits = startCredits;
      double totalIncome = 0;
      const auto stepTracked = [&](double ticks) {
        for (double i = 0; i < ticks; i++) {
          const double before = p->credits;
          step(s->ctx, s->world);
          if (p->credits > before) totalIncome += p->credits - before;
          opB->hp = opB->maxHp;
          opA->hp = opA->maxHp;
        }
      };
      const auto checkConservation = [&](std::string tag) {
        const double curP = currentPrice(s->ctx, s->world, 0)->total;
        const double refundable = base::floor(sellRefund * curP);
        test::ok(p->credits + refundable <= startCredits + totalIncome,
                 base::cat("Credit conservation violated (", tag, ", sellRefund=", sellRefund, ", seed=", seed, "): wallet=", p->credits,
                           " + refundable=", refundable, " > start=", startCredits, " + income=", totalIncome));
      };
      for (double round = 0; round < 35; round++) {
        const double action = rng();
        if (action < 0.35) {
          // Buy / reshape random subset of Programs + random Compute/Weapon augments.
          const double count = randInt(rng, 1, 3);
          const base::Array<base::Ref<ProgramDef>> chosen;
          const base::Set<std::string> seen;
          for (double j = 0; j < count; j++) {
            const auto prog = pick(rng, pool);
            if (!seen.has(prog->id)) {
              seen.add(prog->id);
              chosen.push(prog);
            }
          }
          const auto req =
              base::make<BuildRequest>({.augments = {{"compute", randInt(rng, 0, 3)}, {"weapon", randInt(rng, 0, 2)}}, .programs = chosen});
          const auto q = quoteBuild(s->ctx, s->world, 0, base::toJson(req));
          if (q->ok && q->cost <= p->credits) {
            const auto res = commitBuild(s->ctx, s->world, 0, base::toJson(req),
                                         base::make<QuoteRef>({.revision = q->revision, .cost = q->cost, .refund = q->refund}));
            test::equal(res->ok, true);
          }
          checkConservation(base::cat("buy#", round));
        } else if (action < 0.65 && p->programs.length() > 0) {
          // Refill one active Program (simulating time passing) and cast it, then optionally sell immediately.
          const auto ps = pick(rng, p->programs);
          if (ps->prog->kind != ProgramKind::passive) {
            ps->charges = base::max(1, ps->charges);
            submitCommand(
                s->ctx, s->world, 0,
                base::JsonObject{{"type", "cast"}, {"program", ps->prog->id}, {"target", aliasFor(s, 0, opB)}, {"x", opB->x}, {"y", opB->y}});
          }
          stepTracked(randInt(rng, 1, 6));
          checkConservation(base::cat("cast#", round));
        } else if (action < 0.85) {
          // Attempt full sell to empty build.
          const auto empty = base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}});
          const auto q = quoteBuild(s->ctx, s->world, 0, base::toJson(empty));
          if (q->ok && q->cost <= p->credits) commitBuild(s->ctx, s->world, 0, base::toJson(empty));
          checkConservation(base::cat("sell#", round));
        } else {
          // Wait random ticks (allowing delays, shots, zones, pets, statuses to land and expire).
          stepTracked(randInt(rng, 5, 45));
          checkConservation(base::cat("wait#", round));
        }
      }
      // Wait long enough for everything to expire, sell everything, and verify final wallet <= start + income.
      stepTracked(30 * 8);
      commitBuild(s->ctx, s->world, 0, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}})));
      test::equal(retainedPrograms(s->world, 0, {}).length(), 0, "all reservations should clear after expiry");
      test::equal(reservedAugments(s->world, 0, {}).keys().length(), 0, "all snapshotted Augment reservations should clear");
      checkConservation("final");
    }
  }
}

// ---- Invariant (b): No free power, additive non-subsidy, monotonicity, condition floors ----

CL_TEST("invariant (b): randomized AST sweep — no Program lowers build price, monotonicity holds, no zero-rate source") {
  const auto s = scene();
  const auto pc = s->ctx->pricing;
  const double programFloor = pc->coefficients["programFloor"];
  const double floor = pc->coefficients["conditionFloor"];
  const auto rng = mulberry32(424242);
  const auto randomPayload = [&](double depth) -> base::Json {
    const auto kind = pick(rng, base::Array<std::string>{"dmg", "shield", "buff", "debuff", "slow", "stun", "dr", "echo", "stance", "heal"});
    if (kind == "dmg") {
      base::Json amount;
      if (rng() < 0.35) {
        const base::JsonObject parts{
            {"flat", randInt(rng, 20, 120)},
            {pick(rng, base::Array<std::string>{"fireRate", "attackRange", "lifesteal", "critChance", "moveSpeed", "rechargeHaste"}), 1}};
        amount = parts;
      } else
        amount = randInt(rng, 20, 200);
      return base::JsonObject{
          {"block", "dmg.direct"}, {"amount", amount}, {"type", pick(rng, base::Array<std::string>{"kinetic", "tech", "override"})}};
    }
    if (kind == "shield") return base::JsonObject{{"block", "def.shield"}, {"amount", randInt(rng, 30, 250)}, {"seconds", randInt(rng, 1, 8)}};
    if (kind == "buff")
      return base::JsonObject{{"block", "st.buff"},
                              {"stat", pick(rng, base::Array<std::string>{"weaponPower", "plating", "firewall", "regen"})},
                              {"amount", randInt(rng, 10, 90)},
                              {"seconds", randInt(rng, 2, 15)}};
    if (kind == "debuff")
      return base::JsonObject{{"block", "st.debuff"},
                              {"stat", pick(rng, base::Array<std::string>{"plating", "firewall", "weaponPower"})},
                              {"amount", randInt(rng, 5, 60)},
                              {"seconds", randInt(rng, 1, 8)}};
    if (kind == "slow") {
      const auto n = base::JsonObject{{"block", "cc.slow"}, {"pct", randInt(rng, 1, 6) / 10}, {"seconds", randInt(rng, 1, 5)}};
      if (rng() < 0.35)
        n.set("scale",
              base::JsonObject{{"pct", base::JsonObject{{pick(rng, base::Array<std::string>{"compute", "attackRange", "lifesteal"}), 0.001}}}});
      return n;
    }
    if (kind == "stun") return base::JsonObject{{"block", "cc.stun"}, {"seconds", 0.25 * randInt(rng, 1, 8)}};
    if (kind == "dr")
      return base::JsonObject{
          {"block", "def.damage_reduction"}, {"pct", randInt(rng, 1, 6) / 10}, {"flat", randInt(rng, 0, 80)}, {"seconds", randInt(rng, 1, 10)}};
    if (kind == "echo")
      return base::JsonObject{
          {"block", "dmg.echo"}, {"pct", randInt(rng, 1, 6) / 10}, {"flat", randInt(rng, 0, 50)}, {"seconds", randInt(rng, 1, 4)}};
    if (kind == "stance")
      return base::JsonObject{{"block", "frm.stance"},   {"gainStat", "weaponPower"},           {"gainAmount", randInt(rng, 10, 100)},
                              {"tradeStat", "firewall"}, {"tradeAmount", randInt(rng, 5, 100)}, {"seconds", randInt(rng, 2, 12)}};
    return base::JsonObject{{"block", "def.heal"}, {"amount", randInt(rng, 30, 200)}, {"seconds", depth == 0 ? 0 : randInt(rng, 1, 6)}};
  };
  const auto randomDelivery = [&](bool channel) {
    const auto effect = randomPayload(0);
    const bool helpful = BLOCKS()[effect["block"].asString()]->helpful == true;
    if (helpful && !channel) return base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{effect}}};
    return base::JsonObject{{"block", helpful ? "del.target_ally" : "del.target_enemy"},
                            {"range", channel ? 10 : randInt(rng, 5, 14)},
                            {"effects", base::JsonArray{effect}}};
  };
  const auto randomProgram = [&](std::string id) {
    const auto mode = pick(rng, base::Array<std::string>{"active", "toggle_neg", "toggle_pos", "passive_standing", "periodic", "channel"});
    if (mode == "toggle_neg")
      return base::make<ProgramDef>(
          {.id = id,
           .root = base::JsonObject{
               {"block", "act.toggle"},
               {"charges", rchTime(randInt(rng, 1, 10))},
               {"upkeep", base::JsonObject{{"block", "res.cost"}, {"energy", randInt(rng, 2, 20)}}},
               {"while",
                base::JsonArray{base::JsonObject{
                    {"block", "del.self"},
                    {"effects", base::JsonArray{base::JsonObject{{"block", "st.debuff"},
                                                                 {"stat", pick(rng, base::Array<std::string>{"weaponPower", "plating", "firewall"})},
                                                                 {"amount", randInt(rng, 50, 200)},
                                                                 {"seconds", 2}},
                                                base::JsonObject{{"block", "cc.slow"}, {"pct", randInt(rng, 1, 8) / 10}, {"seconds", 2}}}}}}}}});
    if (mode == "toggle_pos")
      return base::make<ProgramDef>(
          {.id = id,
           .root = base::JsonObject{
               {"block", "act.toggle"},
               {"charges", rchTime(randInt(rng, 1, 10))},
               {"upkeep", base::JsonObject{{"block", "res.cost"}, {"energy", randInt(rng, 2, 15)}}},
               {"while", base::JsonArray{base::JsonObject{
                             {"block", "del.self"},
                             {"effects", base::JsonArray{pick(rng, base::JsonArray{base::JsonObject{{"block", "st.buff"},
                                                                                                    {"stat", "weaponPower"},
                                                                                                    {"amount", randInt(rng, 10, 80)},
                                                                                                    {"seconds", 2}},
                                                                                   base::JsonObject{{"block", "frm.stance"},
                                                                                                    {"gainStat", "weaponPower"},
                                                                                                    {"gainAmount", randInt(rng, 20, 80)},
                                                                                                    {"tradeStat", "plating"},
                                                                                                    {"tradeAmount", randInt(rng, 10, 80)},
                                                                                                    {"seconds", 2}}})}}}}}}});
    if (mode == "passive_standing") {
      const auto choice = pick(rng, base::Array<std::string>{"buff", "debuff", "zone_clone", "zone_banish"});
      if (choice == "buff")
        return base::make<ProgramDef>(
            {.id = id,
             .root = base::JsonObject{
                 {"block", "act.passive"},
                 {"standing", base::JsonArray{base::JsonObject{{"block", "st.buff"},
                                                               {"stat", pick(rng, base::Array<std::string>{"weaponPower", "plating", "firewall"})},
                                                               {"amount", randInt(rng, 10, 100)},
                                                               {"seconds", 2}}}}}});
      if (choice == "debuff")
        return base::make<ProgramDef>(
            {.id = id,
             .root = base::JsonObject{
                 {"block", "act.passive"},
                 {"standing",
                  base::JsonArray{base::JsonObject{
                      {"block", "del.self"},
                      {"effects", base::JsonArray{base::JsonObject{
                                      {"block", "st.debuff"}, {"stat", "plating"}, {"amount", randInt(rng, 20, 100)}, {"seconds", 2}}}}}}}}});
      if (choice == "zone_clone")
        return base::make<ProgramDef>(
            {.id = id,
             .root = base::JsonObject{
                 {"block", "act.passive"},
                 {"standing", base::JsonArray{base::JsonObject{
                                  {"block", "wld.zone"},
                                  {"radius", 4},
                                  {"seconds", 2},
                                  {"interval", 1},
                                  {"follow", true},
                                  {"effects", base::JsonArray{base::JsonObject{
                                                  {"block", "wld.clone"}, {"integrity", 300}, {"damageShare", 0.4}, {"seconds", 5}}}}}}}}});
      return base::make<ProgramDef>(
          {.id = id,
           .root = base::JsonObject{{"block", "act.passive"},
                                    {"standing", base::JsonArray{base::JsonObject{
                                                     {"block", "wld.zone"},
                                                     {"radius", 4},
                                                     {"seconds", 2},
                                                     {"interval", 1},
                                                     {"follow", true},
                                                     {"effects", base::JsonArray{base::JsonObject{{"block", "cc.banish"}, {"seconds", 1.5}}}}}}}}});
    }
    if (mode == "periodic")
      return base::make<ProgramDef>(
          {.id = id,
           .root = base::JsonObject{
               {"block", "act.passive"},
               {"trigger", base::JsonObject{{"block", "trg.periodic"},
                                            {"seconds", randInt(rng, 2, 15)},
                                            {"effects", base::JsonArray{base::JsonObject{{"block", "del.self"},
                                                                                         {"effects", base::JsonArray{randomPayload(1)}}}}}}}}});
    if (mode == "channel")
      return base::make<ProgramDef>(
          {.id = id,
           .root = base::JsonObject{
               {"block", "act.channel"},
               {"seconds", randInt(rng, 1, 5)},
               {"interval", 0.5},
               {"breaksOnDamage", rng() < 0.5},
               {"charges", rchTime(randInt(rng, 4, 20))},
               {"onStart", base::JsonArray{randomDelivery(true)}},
               {"onTick", base::JsonArray{base::JsonObject{
                              {"block", "del.self"},
                              {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 30}, {"seconds", 1}}}}}}}}});
    const auto del = randomDelivery(false);
    const double seconds = randInt(rng, 2, 20);
    return base::make<ProgramDef>(
        {.id = id,
         .root = base::JsonObject{{"block", "act.active"}, {"charges", rchTime(seconds, randInt(rng, 1, 3))}, {"do", base::JsonArray{del}}}});
  };
  for (double i = 0; i < 100; i++) {
    const base::Record<double> baseAugs{{"weapon", randInt(rng, 0, 12)},   {"fireRate", randInt(rng, 0, 10)}, {"compute", randInt(rng, 0, 12)},
                                        {"integrity", randInt(rng, 0, 8)}, {"plating", randInt(rng, 0, 10)},  {"firewall", randInt(rng, 0, 10)},
                                        {"chassis", randInt(rng, 0, 6)}};
    const auto p1 = randomProgram(base::cat("p1_", i));
    const auto p2 = randomProgram(base::cat("p2_", i));
    const auto c1 = compileProgram(base::toJson(p1), BLOCKS(), s->ctx->rules->programs);
    const auto c2 = compileProgram(base::toJson(p2), BLOCKS(), s->ctx->rules->programs);
    test::ok(c1->program, base::cat("generated p1_", i, " failed: ", c1->errors.join("; ")));
    test::ok(c2->program, base::cat("generated p2_", i, " failed: ", c2->errors.join("; ")));
    const double basePrice = priceBuild(pc, baseAugs, {})->total;
    const double withOne = priceBuild(pc, baseAugs, {*c1->program})->total;
    const double withTwo = priceBuild(pc, baseAugs, {*c1->program, *c2->program})->total;
    test::ok(withOne >= basePrice + programFloor,
             base::cat("adding Program ", p1->id, " must add at least programFloor (", withOne, " < ", basePrice, " + ", programFloor, ")"));
    test::ok(withTwo >= withOne, base::cat("adding second Program ", p2->id, " must never reduce build price (", withTwo, " < ", withOne, ")"));
    // Augment monotonicity: bumping any of the 23 Augments by +1 must strictly raise or maintain price.
    const auto bumpStat =
        pick(rng, base::Array<std::string>{"weapon",     "fireRate",       "attackRange", "projectileSpeed", "critChance",   "lifesteal",
                                           "kineticPen", "techPen",        "integrity",   "integrityRegen",  "plating",      "firewall",
                                           "chassis",    "resilience",     "healPower",   "mobility",        "vision",       "compute",
                                           "bandwidth",  "bandwidthRegen", "energy",      "energyRegen",     "rechargeHaste"});
    const auto bumpedAugs = baseAugs.clone();
    bumpedAugs.set(bumpStat, baseAugs.get(bumpStat).orElse(0) + 1);
    const double bumpedPrice = priceBuild(pc, bumpedAugs, {*c1->program})->total;
    test::ok(bumpedPrice >= withOne, base::cat("raising augment ", bumpStat, " lowered price (", bumpedPrice, " < ", withOne, ")"));
  }
  // Condition nesting floor & anti-tautology sweep.
  const auto baseNuke = active(
      "nuke", {base::JsonObject{{"block", "del.target_enemy"},
                                {"range", 8},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 200}, {"type", "override"}}}}}});
  const double baseNukePrice =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{baseNuke}})));
  // Deeply nested conditions must never collapse below conditionFloor of the variable portion.
  base::Json nested = base::JsonObject{{"block", "dmg.direct"}, {"amount", 200}, {"type", "override"}};
  for (double d = 0; d < 5; d++)
    nested =
        base::JsonObject{{"block", "cnd.hp"}, {"who", base::mod(d, 2) == 0 ? "target" : "self"}, {"below", 0.05}, {"then", base::JsonArray{nested}}};
  const auto nestedDef = active("nested", {base::JsonObject{{"block", "del.target_enemy"}, {"range", 8}, {"effects", base::JsonArray{nested}}}});
  const double nestedPrice =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{nestedDef}})));
  const double minExpected = programFloor + base::floor((baseNukePrice - programFloor) * floor * 0.9);
  test::ok(nestedPrice >= minExpected, base::cat("nested condition collapsed price: ", nestedPrice, " < ", minExpected));
  // Tautological cnd.distance (below >= delivery range) must give zero discount.
  const auto tautDef = active(
      "taut", {base::JsonObject{
                  {"block", "del.target_enemy"},
                  {"range", 8},
                  {"effects", base::JsonArray{base::JsonObject{
                                  {"block", "cnd.distance"},
                                  {"from", "caster"},
                                  {"below", 8},
                                  {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 200}, {"type", "override"}}}}}}}}});
  test::equal(buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{tautDef}}))),
              baseNukePrice, "tautological cnd.distance gave a discount");
  // Duplicate ancestor condition must give zero additional discount.
  const auto onceDef = active(
      "once", {base::JsonObject{
                  {"block", "del.target_enemy"},
                  {"range", 8},
                  {"effects", base::JsonArray{base::JsonObject{
                                  {"block", "cnd.facing"},
                                  {"relation", "behind"},
                                  {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 200}, {"type", "override"}}}}}}}}});
  const auto twiceDef = active(
      "twice",
      {base::JsonObject{
          {"block", "del.target_enemy"},
          {"range", 8},
          {"effects",
           base::JsonArray{base::JsonObject{
               {"block", "cnd.facing"},
               {"relation", "behind"},
               {"then", base::JsonArray{base::JsonObject{
                            {"block", "cnd.facing"},
                            {"relation", "behind"},
                            {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 200}, {"type", "override"}}}}}}}}}}}});
  test::equal(buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{twiceDef}}))),
              buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{onceDef}}))),
              "duplicate ancestor condition double-discounted price");
  // Every valid rch.* source with a real payload must produce strictly positive charge rate (price > programFloor).
  const auto rechargeSources =
      base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 30}},
                      base::JsonObject{{"block", "rch.hit"}, {"with", "attack"}, {"classes", base::JsonArray{"enemyOperative"}}},
                      base::JsonObject{{"block", "rch.hit"}, {"with", "program"}, {"classes", base::JsonArray{"summon"}}},
                      base::JsonObject{{"block", "rch.last_hit"}, {"classes", base::JsonArray{"summon"}}},
                      base::JsonObject{{"block", "rch.takedown"}},
                      base::JsonObject{{"block", "rch.damage_taken"}, {"amount", 200}, {"classes", base::JsonArray{"enemyOperative"}}},
                      base::JsonObject{{"block", "rch.distance"}, {"metres", 20}},
                      base::JsonObject{{"block", "rch.still"}, {"seconds", 5}},
                      base::JsonObject{{"block", "rch.cover"}, {"seconds", 5}}};
  for (double idx = 0; idx < rechargeSources.length(); idx++) {
    const auto src = rechargeSources[idx];
    const auto def = base::make<ProgramDef>(
        {.id = base::cat("rch_", idx),
         .root = base::JsonObject{
             {"block", "act.active"},
             {"charges", base::JsonObject{{"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{src}}}},
             {"do", base::JsonArray{base::JsonObject{
                        {"block", "del.global"},
                        {"side", "enemy"},
                        {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 500}, {"type", "override"}}}}}}}}});
    const auto norm =
        normaliseBuild(s->ctx->rules, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{def}})));
    test::equal(norm.is<BuildProblem>(), false,
                base::cat("source ", base::stringify(src),
                          " failed validation: ", norm.is<BuildProblem>() ? norm.as<BuildProblem>()->errors.join("; ") : ""));
    const double p =
        buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{def}})));
    test::ok(p > 200, base::cat("source ", base::stringify(src), " collapsed 500-Override global nuke to ", p, " Cr"));
  }
}

// ---- Invariant (c): State-independence of purchase price ----

CL_TEST("invariant (c): purchase price is completely independent of transient combat state") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto req = base::make<BuildRequest>(
      {.augments = {{"weapon", 4}, {"compute", 3}, {"plating", 2}},
       .programs = base::Array<base::Ref<ProgramDef>>{
           base::make<ProgramDef>(
               {.id = "tog",
                .root = base::JsonObject{{"block", "act.toggle"},
                                         {"charges", rchTime(4)},
                                         {"upkeep", base::JsonObject{{"block", "res.cost"}, {"energy", 6}}},
                                         {"while",
                                          base::JsonArray{base::JsonObject{
                                              {"block", "del.self"},
                                              {"effects", base::JsonArray{base::JsonObject{
                                                              {"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 40}, {"seconds", 2}}}}}}}}}),
           active("bolt",
                  {base::JsonObject{
                      {"block", "del.target_enemy"},
                      {"range", 10},
                      {"effects", base::JsonArray{base::JsonObject{
                                      {"block", "cnd.hp"},
                                      {"who", "target"},
                                      {"below", 0.5},
                                      {"then", base::JsonArray{base::JsonObject{
                                                   {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 80}, {"compute", 0.5}}}}}}}}}}})}});
  place(s, a, 10, 20);
  s->world->players[A]->credits = 50000;
  const auto q0 = quoteBuild(s->ctx, s->world, A, base::toJson(req));
  test::ok(q0->ok, base::cat("q0 failed: ", q0->reason.orElse("null"), " ", q0->errors.join("; ")));
  const double baseline = q0->price;
  // Mutate transient combat states: low HP, enemy HP, charges, tick, toggle ON vs OFF, position.
  commitBuild(s->ctx, s->world, A, base::toJson(req));
  recharge(s, A);
  cast(s, A, "tog", base::make<CastOptions>({}), 2);  // toggle ON
  a->hp = base::max(1, a->maxHp * 0.15);
  b->hp = base::max(1, b->maxHp * 0.1);
  s->world->tick += 900;
  place(s, a, 10, 20);
  const auto qToggleOn = quoteBuild(s->ctx, s->world, A, base::toJson(req));
  test::equal(qToggleOn->price, baseline, "toggle ON and low HP must not change quoted price");
  cast(s, A, "tog", base::make<CastOptions>({}), 2);  // toggle OFF
  a->hp = a->maxHp;
  programState(s, A, "bolt")->charges = 0;
  place(s, a, 10, 20);
  const auto qToggleOff = quoteBuild(s->ctx, s->world, A, base::toJson(req));
  test::equal(qToggleOff->price, baseline, "toggle OFF and 0 charges must not change quoted price");
}

// ---- Invariant (e): Per-player tick budget isolation and entity caps ----

CL_TEST("invariant (e): Seat 0 flood never drops Seat 1 spells and respects hard entity caps") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 35, 20);
  place(s, b, 43, 20);
  // Seat 0 equips heavy periodic/zone/summon/enclosure spammers (all legal ASTs).
  const base::Array<base::Ref<ProgramDef>> floodProgs = {
      base::make<ProgramDef>(
          {.id = "flood_zone",
           .root = base::JsonObject{{"block", "act.passive"},
                                    {"trigger", base::JsonObject{{"block", "trg.periodic"},
                                                                 {"seconds", 0.5},
                                                                 {"effects", base::JsonArray{base::JsonObject{
                                                                                 {"block", "wld.zone"},
                                                                                 {"radius", 6},
                                                                                 {"seconds", 4},
                                                                                 {"interval", 0.25},
                                                                                 {"effects", base::JsonArray{base::JsonObject{
                                                                                                 {"block", "dmg.direct"}, {"amount", 5}}}}}}}}}}}),
      base::make<ProgramDef>({.id = "flood_pet",
                              .root = base::JsonObject{{"block", "act.passive"},
                                                       {"trigger", base::JsonObject{{"block", "trg.periodic"},
                                                                                    {"seconds", 0.5},
                                                                                    {"effects", base::JsonArray{base::JsonObject{
                                                                                                    {"block", "wld.pet"},
                                                                                                    {"integrity", 100},
                                                                                                    {"amount", 5},
                                                                                                    {"attackRange", 4},
                                                                                                    {"moveSpeed", 4},
                                                                                                    {"aps", 1},
                                                                                                    {"seconds", 8},
                                                                                                    {"maxActive", 2}}}}}}}}),
      base::make<ProgramDef>(
          {.id = "flood_enc",
           .root = base::JsonObject{{"block", "act.active"},
                                    {"charges", rchTime(0.5, 5)},
                                    {"do", base::JsonArray{base::JsonObject{
                                               {"block", "wld.enclosure"}, {"range", 8}, {"radius", 4}, {"seconds", 4}, {"integrity", 200}}}}}})};
  const auto oppStrike = active(
      "opp_strike", {base::JsonObject{{"block", "del.target_enemy"},
                                      {"range", 12},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}}}},
                     base::JsonObject{{"block", "del.self"},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 100}, {"seconds", 3}}}}}});
  const auto flood = base::make<BuildRequest>({.augments = {}, .programs = floodProgs});
  test::ok(buildPrice(s->ctx, base::toJson(flood)) > 0, "the full flood build has a valid price");
  equip(s, A, floodProgs, {}, true, buildPrice(s->ctx, base::toJson(flood)));
  equip(s, B, {oppStrike});
  // Run several casts of flood_enc while periodic zones & turrets accumulate, then fire Seat 1's spell repeatedly.
  for (double round = 0; round < 5; round++) {
    recharge(s, A);
    submitCommand(s->ctx, s->world, A, base::JsonObject{{"type", "cast"}, {"program", "flood_enc"}, {"x", b->x}, {"y", b->y}});
    run(s, 15);
    const double beforeHp = a->hp;
    recharge(s, B);
    cast(s, B, "opp_strike", base::make<CastOptions>({.target = a}), 1);
    test::ok(a->hp < beforeHp, base::cat("round ", round, ": Seat 1's spell was dropped by Seat 0's flood"));
    test::ok(b->shield > 0, base::cat("round ", round, ": Seat 1's shield was dropped by Seat 0's flood"));
    a->hp = a->maxHp;
    b->hp = b->maxHp;
  }
  // Verify live summon and zone caps for Seat 0 stayed strictly bounded.
  const double seat0Summons = s->world->entities.filter([&](base::Ref<Entity> e) { return e->alive && e->isSummon && e->seat == A; }).length();
  const double seat0Zones =
      s->world->entities.filter([&](base::Ref<Entity> e) { return e->alive && e->kind == EntityKind::zone && e->seat == A; }).length();
  test::ok(seat0Summons <= 12, base::cat("Seat 0 summons exceeded per-seat cap: ", seat0Summons));
  test::ok(seat0Zones <= 48, base::cat("Seat 0 zones exceeded hard cap: ", seat0Zones));
}

// ---- Invariant (f): Validator fuzz — illegal & adversarial ASTs rejected cleanly ----

CL_TEST("invariant (f): adversarial AST fuzz rejected cleanly without throwing") {
  const auto s = scene();
  // Build an over-deep condition chain (> MAX_TREE_DEPTH = 12).
  base::Json deep = base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}};
  for (double i = 0; i < 16; i++) deep = base::JsonObject{{"block", "cnd.hp"}, {"who", "self"}, {"below", 0.9}, {"then", base::JsonArray{deep}}};
  const base::Array<std::tuple<std::string, base::Ref<ProgramDef>>> illegal = {
      {"depth > 12", active("deep", {deep})},
      {"homing speed 1e-6",
       active("slow_homing", {base::JsonObject{{"block", "del.target_enemy"},
                                               {"range", 10},
                                               {"speed", 0.000001},
                                               {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}}}}}})},
      {"homing speed 4.9",
       active("sub5_homing", {base::JsonObject{{"block", "del.target_enemy"},
                                               {"range", 10},
                                               {"speed", 4.9},
                                               {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}}}}}})},
      {"tiny HoT 0.05s",
       active("tiny_hot",
              {base::JsonObject{{"block", "del.self"},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 100}, {"seconds", 0.05}}}}}})},
      {"summon inside onDeath",
       active("repro", {base::JsonObject{{"block", "wld.clone"},
                                         {"integrity", 200},
                                         {"damageShare", 0.3},
                                         {"seconds", 5},
                                         {"onDeath", base::JsonArray{base::JsonObject{
                                                         {"block", "wld.clone"}, {"integrity", 200}, {"damageShare", 0.3}, {"seconds", 5}}}}}})},
      {"rch.hit program ownDrone",
       base::make<ProgramDef>({.id = "bad_rch1",
                               .root = base::JsonObject{{"block", "act.active"},
                                                        {"charges", base::JsonObject{{"block", "act.charges"},
                                                                                     {"max", 1},
                                                                                     {"sources", base::JsonArray{base::JsonObject{
                                                                                                     {"block", "rch.hit"},
                                                                                                     {"with", "program"},
                                                                                                     {"classes", base::JsonArray{"ownDrone"}}}}}}},
                                                        {"do", base::JsonArray{base::JsonObject{
                                                                   {"block", "del.self"},
                                                                   {"effects", base::JsonArray{base::JsonObject{
                                                                                   {"block", "def.shield"}, {"amount", 50}, {"seconds", 2}}}}}}}}})},
      {"rch.damage_taken ownDrone",
       base::make<ProgramDef>(
           {.id = "bad_rch2",
            .root =
                base::JsonObject{
                    {"block", "act.active"},
                    {"charges", base::JsonObject{{"block", "act.charges"},
                                                 {"max", 1},
                                                 {"sources", base::JsonArray{base::JsonObject{{"block", "rch.damage_taken"},
                                                                                              {"amount", 200},
                                                                                              {"classes", base::JsonArray{"ownDrone"}}}}}}},
                    {"do", base::JsonArray{base::JsonObject{
                               {"block", "del.self"},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 50}, {"seconds", 2}}}}}}}}})},
      {"passive def.revive without act.charges",
       base::make<ProgramDef>(
           {.id = "bad_rev",
            .root = base::JsonObject{{"block", "act.passive"},
                                     {"trigger",
                                      base::JsonObject{
                                          {"block", "trg.periodic"},
                                          {"seconds", 10},
                                          {"effects",
                                           base::JsonArray{base::JsonObject{
                                               {"block", "del.self"},
                                               {"effects", base::JsonArray{base::JsonObject{
                                                               {"block", "def.revive"}, {"seconds", 10}, {"delay", 1.5}, {"hpPct", 0.7}}}}}}}}}}})},
      {"nested aimless del.circle inside trg.periodic",
       base::make<ProgramDef>(
           {.id = "aimless",
            .root =
                base::JsonObject{
                    {"block", "act.passive"},
                    {"trigger",
                     base::JsonObject{{"block", "trg.periodic"},
                                      {"seconds", 4},
                                      {"effects", base::JsonArray{base::JsonObject{
                                                      {"block", "cnd.hp"},
                                                      {"who", "self"},
                                                      {"below", 0.9},
                                                      {"then", base::JsonArray{base::JsonObject{
                                                                   {"block", "del.circle"},
                                                                   {"range", 8},
                                                                   {"radius", 2},
                                                                   {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"},
                                                                                                                {"amount", 50}}}}}}}}}}}}}})},
      {"scale non-object",
       active("bad_sc1", {base::JsonObject{
                             {"block", "del.target_enemy"},
                             {"range", 8},
                             {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.3}, {"seconds", 2}, {"scale", 123}}}}}})},
      {"scale unknown stat",
       active("bad_sc2", {base::JsonObject{{"block", "del.target_enemy"},
                                           {"range", 8},
                                           {"effects", base::JsonArray{base::JsonObject{
                                                           {"block", "cc.slow"},
                                                           {"pct", 0.3},
                                                           {"seconds", 2},
                                                           {"scale", base::JsonObject{{"pct", base::JsonObject{{"madeUpStat", 0.1}}}}}}}}}})},
      {"scale negative coeff",
       active("bad_sc3", {base::JsonObject{{"block", "del.target_enemy"},
                                           {"range", 8},
                                           {"effects", base::JsonArray{base::JsonObject{
                                                           {"block", "cc.slow"},
                                                           {"pct", 0.3},
                                                           {"seconds", 2},
                                                           {"scale", base::JsonObject{{"pct", base::JsonObject{{"compute", -0.01}}}}}}}}}})},
      {"scale over max coeff",
       active("bad_sc4", {base::JsonObject{{"block", "del.target_enemy"},
                                           {"range", 8},
                                           {"effects", base::JsonArray{base::JsonObject{
                                                           {"block", "cc.slow"},
                                                           {"pct", 0.3},
                                                           {"seconds", 2},
                                                           {"scale", base::JsonObject{{"pct", base::JsonObject{{"compute", 999}}}}}}}}}})},
      {"scale non-scalable drawback",
       active("bad_sc5", {base::JsonObject{{"block", "del.self"},
                                           {"effects", base::JsonArray{base::JsonObject{
                                                           {"block", "frm.stance"},
                                                           {"gainStat", "weaponPower"},
                                                           {"gainAmount", 30},
                                                           {"tradeStat", "plating"},
                                                           {"tradeAmount", 10},
                                                           {"seconds", 6},
                                                           {"scale", base::JsonObject{{"tradeAmount", base::JsonObject{{"compute", 0.1}}}}}}}}}})},
      {"scale circular standing buff",
       base::make<ProgramDef>(
           {.id = "bad_sc6",
            .root = base::JsonObject{{"block", "act.passive"},
                                     {"standing",
                                      base::JsonArray{base::JsonObject{
                                          {"block", "del.self"},
                                          {"effects", base::JsonArray{base::JsonObject{
                                                          {"block", "st.buff"},
                                                          {"stat", "weaponPower"},
                                                          {"amount", 20},
                                                          {"scale", base::JsonObject{{"amount", base::JsonObject{{"weaponPower", 0.1}}}}}}}}}}}}})},
      {"buff compute rejected",
       active("bad_comp", {base::JsonObject{{"block", "del.self"},
                                            {"effects", base::JsonArray{base::JsonObject{
                                                            {"block", "st.buff"}, {"stat", "compute"}, {"amount", 50}, {"seconds", 4}}}}}})}};
  for (const auto& [label, def] : illegal) {
    const auto res =
        normaliseBuild(s->ctx->rules, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{def}})));
    test::ok(res.is<BuildProblem>(), base::cat("expected illegal AST \"", label, "\" to be rejected"));
    test::ok(res.as<BuildProblem>()->errors.length() > 0, base::cat("expected diagnostic problem for \"", label, "\""));
  }
}

// ---- Invariant (g): View / fog non-leakage & vis.disguise sweep across all Drone archetypes ----

CL_TEST("invariant (g): vis.disguise hides real handle, matches Drone archetype stats, and blocks real-alias probes") {
  for (const auto& asType : base::Array<std::string>{"melee", "ranged", "siege"}) {
    const auto s = duel();
    const auto a = operative(s, A);
    const auto b = operative(s, B);
    place(s, a, 38, 20);
    place(s, b, 44, 20);
    const double realAliasA = aliasFor(s, B, a);
    const auto disguiseProg =
        active("disg", {base::JsonObject{{"block", "del.self"},
                                         {"effects", base::JsonArray{base::JsonObject{{"block", "vis.disguise"}, {"as", asType}, {"seconds", 6}}}}}});
    equip(s, A, {disguiseProg});
    cast(s, A, "disg", base::make<CastOptions>({}), 1);
    const auto viewB = buildPlayerView(s->ctx, s->world, B);
    test::equal(viewB->entities.some([&](base::Ref<EntityView> e) { return e->id == realAliasA; }), false,
                base::cat("disguise(", asType, ") leaked real Operative alias"));
    const auto fake = viewB->entities.find([&](base::Ref<EntityView> e) { return e->team == ViewTeam::A && e->kind == EntityViewKind::drone; });
    test::ok(fake, base::cat("disguise(", asType, ") should appear as a team A drone"));
    const auto spec = s->ctx->rules->drones->types[*base::enumFrom<DroneType>(asType)];
    test::equal(fake->maxIntegrity, spec->maxHp, base::cat("disguise(", asType, ") maxIntegrity mismatch"));
    test::equal(fake->radius, spec->radius, base::cat("disguise(", asType, ") radius mismatch"));
    test::equal(fake->moveSpeed, spec->speed * s->ctx->rules->tickRate, base::cat("disguise(", asType, ") moveSpeed mismatch"));
    test::equal(fake->attackCharge, 0, base::cat("disguise(", asType, ") must hide attackCharge as 0"));
    // Probing with the real Operative alias must be rejected with notVisible.
    const auto attackCmd = submitCommand(s->ctx, s->world, B, base::JsonObject{{"type", "attack"}, {"target", realAliasA}});
    test::ok(attackCmd != base::none);
    run(s, 3);
    const auto rej = privateEvents(s, B, "rejected");
    test::ok(rej.some([&](base::Record<base::Json> ev) { return ev.get("reason").orElse(base::Json{}) == "notVisible"; }),
             base::cat("disguise(", asType, ") allowed target probe via real Operative alias"));
  }
  // Fog / stealth indistinguishability: two worlds where hidden enemy stands at different coordinates (both outside tower true-sight) produce identical enemy views.
  const auto s1 = duel();
  const auto s2 = duel();
  for (const auto& sc : base::Array<base::Ref<Scene>>{s1, s2}) {
    place(sc, operative(sc, B), 40, 20);
    equip(sc, A,
          {active("st", {base::JsonObject{{"block", "del.self"},
                                          {"effects", base::JsonArray{base::JsonObject{{"block", "vis.stealth"}, {"seconds", 4}}}}}})});
  }
  place(s1, operative(s1, A), 33, 20);
  place(s2, operative(s2, A), 36, 20);
  cast(s1, A, "st", base::make<CastOptions>({}), 1);
  cast(s2, A, "st", base::make<CastOptions>({}), 1);
  const auto v1 = buildPlayerView(s1->ctx, s1->world, B);
  const auto v2 = buildPlayerView(s2->ctx, s2->world, B);
  test::deepEqual(v1->entities, v2->entities, "stealthed enemy position leaked into opponent view");
}

// ---- Invariant (h) & (i): Charge transmutation guard & hashWorld completeness ----

CL_TEST("invariant (h, i): charge scaling prevents transmutation and hashWorld covers Wave 5-8 fields") {
  const auto s = scene();
  const auto p = s->world->players[0];
  p->credits = 1000000;
  // Same skeleton upgrade: 50 dmg -> 500 dmg must scale banked charges down so charge value never inflates.
  const auto small =
      active("beam",
             {base::JsonObject{{"block", "del.target_enemy"},
                               {"range", 10},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}, {"type", "override"}}}}}},
             base::JsonObject{{"charges", rchTime(15, 2)}});
  const auto big =
      active("beam",
             {base::JsonObject{{"block", "del.target_enemy"},
                               {"range", 10},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 500}, {"type", "override"}}}}}},
             base::JsonObject{{"charges", rchTime(15, 2)}});
  const double pSmall =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{small}})));
  const double pBig =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{big}})));
  test::equal(commitBuild(s->ctx, s->world, 0,
                          base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{small}})))
                  ->ok,
              true);
  const auto ps1 = programState(s, 0, "beam");
  ps1->charges = 2;
  ps1->fill = 0;
  test::equal(
      commitBuild(s->ctx, s->world, 0, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{big}})))
          ->ok,
      true);
  const auto ps2 = programState(s, 0, "beam");
  const double afterProgress = ps2->charges + ps2->fill;
  test::ok(afterProgress * pBig <= 2 * pSmall + 1e-6,
           base::cat("charge transmutation amplified value: ", afterProgress, " * ", pBig, " > 2 * ", pSmall));
  // Structural swap under the same id must reset charges and fill to 0.
  const auto swapped =
      active("beam",
             {base::JsonObject{{"block", "del.global"},
                               {"side", "enemy"},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 500}, {"type", "override"}}}}}},
             base::JsonObject{{"charges", rchTime(15, 2)}});
  ps2->charges = 2;
  ps2->fill = 0;
  test::equal(commitBuild(s->ctx, s->world, 0,
                          base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{swapped}})))
                  ->ok,
              true);
  const auto ps3 = programState(s, 0, "beam");
  test::equal(ps3->charges, 0, "structural swap must reset charges to 0");
  test::equal(ps3->fill, 0, "structural swap must reset fill to 0");
  // hashWorld completeness sweep across Wave 5-8 fields.
  const auto h0 = hashWorld(s->world);
  const auto op = operative(s, 0);
  const auto checkHashChange = [&](std::string label, base::Fn<void()> mutate, base::Fn<void()> revert) {
    mutate();
    const auto h1 = hashWorld(s->world);
    revert();
    test::notEqual(h1, h0, base::cat("hashWorld failed to detect mutation of ", label));
  };
  checkHashChange("entity.stealth", [&] { op->stealth = 1; }, [&] { op->stealth = 0; });
  checkHashChange("entity.stealthRadius", [&] { op->stealthRadius = 5; }, [&] { op->stealthRadius = 0; });
  checkHashChange("entity.trueSight", [&] { op->trueSight = 8; }, [&] { op->trueSight = 0; });
  checkHashChange("entity.disguise", [&] { op->disguise = "melee"; }, [&] { op->disguise = ""; });
  checkHashChange("entity.disguiseAlias", [&] { op->disguiseAlias.set(1, 999); }, [&] { op->disguiseAlias.set(1, 0); });
  checkHashChange("entity.prot", [&] { op->prot = 1; }, [&] { op->prot = 0; });
  checkHashChange("entity.cc", [&] { op->cc = 1; }, [&] { op->cc = 0; });
  checkHashChange("entity.dmgRedPct", [&] { op->dmgRedPct = 0.4; }, [&] { op->dmgRedPct = 0; });
  checkHashChange("entity.dmgRedFlat", [&] { op->dmgRedFlat = 30; }, [&] { op->dmgRedFlat = 0; });
  checkHashChange("entity.hpFloor", [&] { op->hpFloor = 0.1; }, [&] { op->hpFloor = 0; });
  checkHashChange("entity.healCut", [&] { op->healCut = 0.5; }, [&] { op->healCut = 0; });
  checkHashChange("entity.isSummon", [&] { op->isSummon = true; }, [&] { op->isSummon = false; });
  checkHashChange("entity.terrainPass", [&] { op->terrainPass = true; }, [&] { op->terrainPass = false; });
}

// ---- Sharpened Invariant (g): Fog-of-war, automatic targeting, bound objects, illusions, attackCharge, intra-tick vision ----

CL_TEST(
    R"(invariant (g): automatic targeting (split/chain/bounce), bound objects, illusions, attackCharge, and intra-tick relocations never leak private state)") {
  // 1. Auto-targeting (del.split, del.chain, hit.bounce) never acquires a stealthed enemy next to a visible target.
  const auto mkAutoWorld = [&](bool withStealthedEnemy) {
    const auto s = duel(5);
    const auto a = operative(s, A);
    const auto b = operative(s, B);
    const auto b2 = operative(s, 3);
    place(s, a, 43, 20);
    place(s, b, 46, 20);
    place(s, b2, 70, 20);  // start in fog so casting stealth is unseen
    const auto split = base::make<ProgramDef>(
        {.id = "split",
         .root = base::JsonObject{
             {"block", "act.passive"},
             {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                          {"affects", base::JsonArray{"operative", "drone"}},
                                          {"effects", base::JsonArray{base::JsonObject{
                                                          {"block", "del.split"},
                                                          {"count", 2},
                                                          {"spread", 8},
                                                          {"share", 0.6},
                                                          {"speed", 0},
                                                          {"effects", base::JsonArray{base::JsonObject{
                                                                          {"block", "dmg.direct"}, {"amount", 80}, {"type", "override"}}}}}}}}}}});
    const auto chain = active(
        "chain",
        {base::JsonObject{
            {"block", "del.target_enemy"},
            {"range", 10},
            {"effects", base::JsonArray{base::JsonObject{
                            {"block", "del.chain"},
                            {"jumps", 2},
                            {"jumpRange", 8},
                            {"falloff", 1},
                            {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 80}, {"type", "override"}}}}}}}}});
    const auto bounce = active(
        "bounce", {base::JsonObject{{"block", "del.line"},
                                    {"range", 12},
                                    {"width", 1},
                                    {"speed", 30},
                                    {"hit", base::JsonObject{{"block", "hit.bounce"}, {"bounces", 2}, {"bounceRange", 8}, {"falloff", 1}}},
                                    {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 80}, {"type", "override"}}}}}});
    equip(s, A, {split, chain, bounce});
    equip(s, 3, {active("st", {base::JsonObject{{"block", "vis.stealth"}, {"seconds", 6}}})});
    if (withStealthedEnemy) {
      cast(s, 3, "st", base::make<CastOptions>({}), 1);
      place(s, b2, 47.5, 20);
    } else
      run(s, 4);
    orderAttack(s, A, b);
    run(s, 2);
    cast(s, A, "chain", base::make<CastOptions>({.target = b}), 2);
    cast(s, A, "bounce", base::make<CastOptions>({.x = 50, .y = 20}), 6);
    return std::tuple{s, b2};
  };
  const auto [noStealth, noStealthB2] = mkAutoWorld(false);
  const auto [withStealth, b2] = mkAutoWorld(true);
  test::equal(b2->hp, b2->maxHp, "stealthed enemy took zero damage from split/chain/bounce");
  test::equal(base::stringify(buildPlayerView(noStealth->ctx, noStealth->world, A)),
              base::stringify(buildPlayerView(withStealth->ctx, withStealth->world, A)),
              "stealthed enemy nearby produced byte-identical attacker PlayerView");
  // 2. Following wld.zone + orbiting wld.sensor stay hidden with stealthed owner and never advance enemy alias counter.
  const auto mkBoundWorld = [&](bool withAuraOwner) {
    const auto s = duel(5);
    const auto a = operative(s, A);
    const auto b = operative(s, B);
    place(s, a, 43, 20);
    place(s, b, 68, 20);
    const auto aura = base::make<ProgramDef>(
        {.id = "aura",
         .root = base::JsonObject{
             {"block", "act.passive"},
             {"standing",
              base::JsonArray{base::JsonObject{{"block", "wld.zone"},
                                               {"radius", 4},
                                               {"seconds", 1},
                                               {"interval", 1},
                                               {"follow", true},
                                               {"side", "enemy"},
                                               {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.1}, {"seconds", 1}}}}},
                              base::JsonObject{{"block", "wld.sensor"},
                                               {"count", 2},
                                               {"vision", 6},
                                               {"distance", 2},
                                               {"integrity", 100},
                                               {"speed", 8},
                                               {"orbitSeconds", 6}}}}}});
    equip(s, B, {aura, active("st", {base::JsonObject{{"block", "vis.stealth"}, {"seconds", 6}}})});
    cast(s, B, "st", base::make<CastOptions>({}), 1);
    if (withAuraOwner) place(s, b, 46, 20);
    run(s, 2);
    // Spawn a visible Drone afterwards — its alias for team A must NOT shift due to hidden enemy zones/sensors!
    createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 45, 20);
    run(s, 2);
    return s;
  };
  const auto boundA = mkBoundWorld(false);
  const auto boundB = mkBoundWorld(true);
  test::equal(base::stringify(buildPlayerView(boundA->ctx, boundA->world, A)), base::stringify(buildPlayerView(boundB->ctx, boundB->world, A)),
              "stealthed enemy following zones/sensors must not appear or perturb alias counter");
  // 3. attackCharge exposes partial fill only to own team and strictly binary 0|1 to enemies.
  const auto sc = duel(6);
  const auto oa = operative(sc, A);
  const auto ob = operative(sc, B);
  place(sc, oa, 38, 20);
  place(sc, ob, 44, 20);
  const auto arc = base::make<ProgramDef>(
      {.id = "arc",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"charges",
            base::JsonObject{
                {"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.distance"}, {"metres", 10}}}}}},
           {"trigger",
            base::JsonObject{{"block", "trg.on_attack_hit"},
                             {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}, {"type", "override"}}}}}}}});
  equip(sc, A, {arc}, {}, false);
  const auto ps = programState(sc, A, "arc");
  ps->charges = 0;
  ps->fill = 0.6;
  const auto ownView = buildPlayerView(sc->ctx, sc->world, A)->entities.find([&](base::Ref<EntityView> e) { return e->seat == A; });
  const auto foeView = buildPlayerView(sc->ctx, sc->world, B)->entities.find([&](base::Ref<EntityView> e) { return e->seat == A; });
  test::ok(ownView && base::abs(ownView->attackCharge - 0.6) < 0.01, "own team sees partial fill");
  test::equal(foeView ? base::Opt<double>(foeView->attackCharge) : base::none, 0, "enemy sees 0 while attack passive is unprimed");
  ps->charges = 1;
  ps->fill = 0;
  const auto primed = buildPlayerView(sc->ctx, sc->world, B)->entities.find([&](base::Ref<EntityView> e) { return e->seat == A; });
  test::equal(primed ? base::Opt<double>(primed->attackCharge) : base::none, 1, "enemy sees 1 once primed");
  // 4. Intra-tick def.rewind into fog emits zero heal events to the enemy team.
  const auto sr = duel(6);
  const auto ra = operative(sr, A);
  const auto rb = operative(sr, B);
  place(sr, ra, 15, 20);  // in fog from rb at x=50
  place(sr, rb, 50, 20);
  equip(sr, A, {active("rew", {base::JsonObject{{"block", "def.rewind"}, {"seconds", 2}, {"keepHigherHp", true}}})});
  run(sr, 65);
  place(sr, ra, 45, 20);  // step into B's vision
  ra->hp = 150;
  run(sr, 2);
  cast(sr, A, "rew", base::make<CastOptions>({}), 1);
  const auto foeEvents = buildPlayerView(sr->ctx, sr->world, B)->events;
  test::equal(foeEvents.some([&](ViewEvent ev) { return ev.is<ViewEventHeal>(); }), false, "def.rewind into fog leaked heal event to enemy");
}

// ---- Invariant (h): Exhaustive field-by-field perturbation sweep of hashWorld ----

CL_TEST("invariant (h): hashWorld detects single-field perturbations across entities, history, objects, statuses, queues, and player state") {
  const auto s = duel(6);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 45, 20);
  const base::Array<base::Ref<ProgramDef>> progs = {
      active("shot", {base::JsonObject{{"block", "del.line"},
                                       {"range", 20},
                                       {"width", 1},
                                       {"speed", 12},
                                       {"hit", base::JsonObject{{"block", "hit.bounce"}, {"bounces", 2}, {"bounceRange", 6}, {"falloff", 0.8}}},
                                       {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}}}}}}),
      active("homing", {base::JsonObject{{"block", "del.target_enemy"},
                                         {"range", 15},
                                         {"speed", 8},
                                         {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}}}}}}),
      active("gate",
             {base::JsonObject{{"block", "mob.portal"}, {"range", 10}, {"radius", 1.5}, {"seconds", 10}, {"twoWay", true}, {"bothTeams", false}}}),
      active("orb", {base::JsonObject{{"block", "wld.pickup"},
                                      {"range", 8},
                                      {"radius", 1.2},
                                      {"seconds", 10},
                                      {"who", "ally"},
                                      {"onPickup", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 20}}}}}}),
      active("eye",
             {base::JsonObject{{"block", "vis.remote_view"}, {"range", 10}, {"vision", 8}, {"seconds", 15}, {"integrity", 100}, {"maxActive", 1}}}),
      active("cln", {base::JsonObject{{"block", "wld.clone"}, {"damageShare", 0.4}, {"damageTakenMul", 2}, {"integrity", 300}, {"seconds", 10}}}),
      active("delay", {base::JsonObject{{"block", "del.delay"},
                                        {"seconds", 2},
                                        {"then", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 50}, {"seconds", 2}}}}}}),
      active("wind", {base::JsonObject{{"block", "def.shield"}, {"amount", 40}, {"seconds", 2}}}, base::JsonObject{{"castTime", 1}}),
      base::make<ProgramDef>({.id = "sens",
                              .root = base::JsonObject{{"block", "act.passive"},
                                                       {"standing", base::JsonArray{base::JsonObject{{"block", "wld.sensor"},
                                                                                                     {"count", 1},
                                                                                                     {"vision", 8},
                                                                                                     {"distance", 3},
                                                                                                     {"integrity", 100},
                                                                                                     {"speed", 8},
                                                                                                     {"orbitSeconds", 6}}}}}}),
      active("hex", {base::JsonObject{{"block", "del.target_enemy"},
                                      {"range", 12},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.3}, {"seconds", 5}},
                                                                  base::JsonObject{{"block", "stk.stack"},
                                                                                   {"key", "m"},
                                                                                   {"on", "target"},
                                                                                   {"op", "add"},
                                                                                   {"add", 1},
                                                                                   {"max", 5},
                                                                                   {"seconds", 5}}}}}})};
  equip(s, A, progs);
  run(s, 65);  // populate multiple 0.5 s history snapshots (4+ entries = 16+ floats)
  cast(s, A, "gate", base::make<CastOptions>({.x = 35, .y = 20}), 1);
  cast(s, A, "orb", base::make<CastOptions>({.x = 41, .y = 20}), 1);
  cast(s, A, "eye", base::make<CastOptions>({.x = 42, .y = 16}), 1);
  cast(s, A, "cln", base::make<CastOptions>({}), 1);
  cast(s, A, "delay", base::make<CastOptions>({}), 1);
  cast(s, A, "hex", base::make<CastOptions>({.target = b}), 1);
  cast(s, A, "shot", base::make<CastOptions>({.x = 15, .y = 20}), 1);
  cast(s, A, "homing", base::make<CastOptions>({.target = b}), 0);
  run(s, 1);
  cast(s, A, "wind", base::make<CastOptions>({}), 0);  // leaves player.casting non-null while homing & shot are in flight
  run(s, 1);
  const auto w = s->world;
  const auto base_ = hashWorld(w);
  const auto check = [&](std::string label, base::Fn<void()> mutate, base::Fn<void()> revert) {
    mutate();
    const auto after = hashWorld(w);
    revert();
    test::notEqual(after, base_, base::cat("hashWorld missed perturbation of ", label));
  };
  // Multi-entry history perturbation (not only the latest entry).
  test::ok(a->history.length() >= 16, "history populated");
  const double oldHist0 = a->history[0];
  check("entity.history[0]", [&] { a->history.set(0, a->history[0] + 1); }, [&] { a->history.set(0, oldHist0); });
  const double oldHistMid = a->history[5];
  check("entity.history[mid]", [&] { a->history.set(5, a->history[5] + 0.5); }, [&] { a->history.set(5, oldHistMid); });
  // Disguise string distinction ("melee" vs "siege").
  a->disguise = "melee";
  const auto hMelee = hashWorld(w);
  a->disguise = "siege";
  const auto hSiege = hashWorld(w);
  a->disguise = "";
  test::notEqual(hMelee, hSiege, "hashWorld must distinguish disguise \"melee\" vs \"siege\"");
  // Objects: shot, homing, portal zone, pickup zone, ward, summon, sensor.
  const auto shotE = w->entities.find([&](base::Ref<Entity> e) { return e->obj && e->obj->is<ShotObject>(); });
  test::ok(shotE && shotE->obj && shotE->obj->is<ShotObject>(), "live shot present");
  check(
      "shot.bouncesLeft",
      [&] {
        if (shotE->obj && shotE->obj->is<ShotObject>()) shotE->obj->as<ShotObject>()->bouncesLeft = 9;
      },
      [&] {
        if (shotE->obj && shotE->obj->is<ShotObject>()) shotE->obj->as<ShotObject>()->bouncesLeft = 2;
      });
  const auto homingE = w->entities.find([&](base::Ref<Entity> e) { return e->obj && e->obj->is<HomingObject>(); });
  test::ok(homingE && homingE->obj && homingE->obj->is<HomingObject>(), "live homing present");
  const double hUntil = homingE->obj->as<HomingObject>()->until;
  check(
      "homing.until",
      [&] {
        if (homingE->obj && homingE->obj->is<HomingObject>()) homingE->obj->as<HomingObject>()->until = hUntil + 5;
      },
      [&] {
        if (homingE->obj && homingE->obj->is<HomingObject>()) homingE->obj->as<HomingObject>()->until = hUntil;
      });
  const auto portalE = w->entities.find(
      [&](base::Ref<Entity> e) { return e->obj && e->obj->is<ZoneObject>() && e->obj->as<ZoneObject>()->mode == ZoneObjectMode::portal; });
  test::ok(portalE && portalE->obj && portalE->obj->is<ZoneObject>(), "live portal present");
  const double oldDestX = *portalE->obj->as<ZoneObject>()->destX;
  check(
      "portal.destX",
      [&] {
        if (portalE->obj && portalE->obj->is<ZoneObject>()) portalE->obj->as<ZoneObject>()->destX = oldDestX + 3;
      },
      [&] {
        if (portalE->obj && portalE->obj->is<ZoneObject>()) portalE->obj->as<ZoneObject>()->destX = oldDestX;
      });
  const auto oldBoth = portalE->obj->as<ZoneObject>()->bothTeams;
  check(
      "portal.bothTeams",
      [&] {
        if (portalE->obj && portalE->obj->is<ZoneObject>()) portalE->obj->as<ZoneObject>()->bothTeams = !oldBoth.orElse(false);
      },
      [&] {
        if (portalE->obj && portalE->obj->is<ZoneObject>()) portalE->obj->as<ZoneObject>()->bothTeams = oldBoth;
      });
  const auto pickupE = w->entities.find(
      [&](base::Ref<Entity> e) { return e->obj && e->obj->is<ZoneObject>() && e->obj->as<ZoneObject>()->mode == ZoneObjectMode::pickup; });
  test::ok(pickupE && pickupE->obj && pickupE->obj->is<ZoneObject>(), "live pickup present");
  check(
      "pickup.pickupWho",
      [&] {
        if (pickupE->obj && pickupE->obj->is<ZoneObject>()) pickupE->obj->as<ZoneObject>()->pickupWho = ZoneObjectPickupWho::any;
      },
      [&] {
        if (pickupE->obj && pickupE->obj->is<ZoneObject>()) pickupE->obj->as<ZoneObject>()->pickupWho = ZoneObjectPickupWho::ally;
      });
  const auto wardE = w->entities.find([&](base::Ref<Entity> e) { return e->obj && e->obj->is<WardObject>(); });
  test::ok(wardE && wardE->obj && wardE->obj->is<WardObject>(), "live ward present");
  const double wUntil = wardE->obj->as<WardObject>()->until;
  check(
      "ward.until",
      [&] {
        if (wardE->obj && wardE->obj->is<WardObject>()) wardE->obj->as<WardObject>()->until = wUntil + 10;
      },
      [&] {
        if (wardE->obj && wardE->obj->is<WardObject>()) wardE->obj->as<WardObject>()->until = wUntil;
      });
  const auto cloneE = w->entities.find(
      [&](base::Ref<Entity> e) { return e->obj && e->obj->is<SummonObject>() && e->obj->as<SummonObject>()->role == SummonObjectRole::clone; });
  test::ok(cloneE && cloneE->obj && cloneE->obj->is<SummonObject>(), "live clone present");
  check(
      "summon.damageTakenMul",
      [&] {
        if (cloneE->obj && cloneE->obj->is<SummonObject>()) cloneE->obj->as<SummonObject>()->damageTakenMul = 3;
      },
      [&] {
        if (cloneE->obj && cloneE->obj->is<SummonObject>()) cloneE->obj->as<SummonObject>()->damageTakenMul = 2;
      });
  const auto sensE = w->entities.find([&](base::Ref<Entity> e) { return e->obj && e->obj->is<SensorObject>(); });
  test::ok(sensE && sensE->obj && sensE->obj->is<SensorObject>(), "live sensor present");
  const double oldPhase = sensE->obj->as<SensorObject>()->phase;
  check(
      "sensor.phase",
      [&] {
        if (sensE->obj && sensE->obj->is<SensorObject>()) sensE->obj->as<SensorObject>()->phase = oldPhase + 15;
      },
      [&] {
        if (sensE->obj && sensE->obj->is<SensorObject>()) sensE->obj->as<SensorObject>()->phase = oldPhase;
      });
  // Status kind collision pairs ("stun" vs "slow", "sleep" vs "stack" vs "stick", "blind" vs "break") and anchors.
  const auto slowSt = w->statuses.find([&](base::Ref<Status> st) { return st->kind == StatusKind::slow; });
  test::ok(slowSt, "slow status present");
  check("status.kind (\"slow\" vs \"stun\")", [&] { slowSt->kind = StatusKind::stun; }, [&] { slowSt->kind = StatusKind::slow; });
  check("status.kind (\"slow\" vs \"sleep\")", [&] { slowSt->kind = StatusKind::sleep; }, [&] { slowSt->kind = StatusKind::slow; });
  const auto hSleep = [&] {
    slowSt->kind = StatusKind::sleep;
    const auto h = hashWorld(w);
    slowSt->kind = StatusKind::slow;
    return h;
  }();
  const auto hStick = [&] {
    slowSt->kind = StatusKind::stick;
    const auto h = hashWorld(w);
    slowSt->kind = StatusKind::slow;
    return h;
  }();
  test::notEqual(hSleep, hStick, "hashWorld must distinguish \"sleep\" vs \"stick\"");
  check("status.ax", [&] { slowSt->ax = 12.5; }, [&] { slowSt->ax = base::none; });
  check("status.anchorId", [&] { slowSt->anchorId = 77; }, [&] { slowSt->anchorId = base::none; });
  const auto oldKey = slowSt->key;
  check("status.key", [&] { slowSt->key = oldKey + "_x"; }, [&] { slowSt->key = oldKey; });
  // fxDelayed & fxQueue separation and FxCtx fields.
  test::ok(w->fxDelayed.length() > 0, "delayed event present");
  const auto ev = w->fxDelayed[0];
  const double oldEvX = ev->c->x;
  check("fxDelayed[0].c.x", [&] { ev->c->x = oldEvX + 4; }, [&] { ev->c->x = oldEvX; });
  check("fxDelayed vs fxQueue", [&] { w->fxQueue.push(*w->fxDelayed.pop()); }, [&] { w->fxDelayed.push(*w->fxQueue.pop()); });
  // Player casting & Program runtime state.
  const auto p0 = w->players[A];
  test::ok(p0->casting != base::none, "casting present");
  const double oldEnd = p0->casting->endTick;
  check("player.casting.endTick", [&] { p0->casting->endTick = oldEnd + 3; }, [&] { p0->casting->endTick = oldEnd; });
  const auto ps0 = p0->programs[0];
  const double oldFill = ps0->fill;
  check("player.programs[0].fill", [&] { ps0->fill = 0.77; }, [&] { ps0->fill = oldFill; });
  const double oldPrice = p0->price;
  check("player.price", [&] { p0->price = oldPrice + 100; }, [&] { p0->price = oldPrice; });
  // Six body stats + deterministic crit accumulator on Entity.
  const double oldCrit = a->critChance;
  check("entity.critChance", [&] { a->critChance = 0.25; }, [&] { a->critChance = oldCrit; });
  const double oldCritAcc = a->critAcc;
  check("entity.critAcc", [&] { a->critAcc = 0.5; }, [&] { a->critAcc = oldCritAcc; });
  const double oldBaseLs = a->baseLifesteal;
  check("entity.baseLifesteal", [&] { a->baseLifesteal = 0.1; }, [&] { a->baseLifesteal = oldBaseLs; });
  const double oldKPen = a->kineticPen;
  check("entity.kineticPen", [&] { a->kineticPen = 0.15; }, [&] { a->kineticPen = oldKPen; });
  const double oldTPen = a->techPen;
  check("entity.techPen", [&] { a->techPen = 0.15; }, [&] { a->techPen = oldTPen; });
  const double oldHpPow = a->healPower;
  check("entity.healPower", [&] { a->healPower = 0.2; }, [&] { a->healPower = oldHpPow; });
  const double oldRH = a->baseRechargeHaste;
  check("entity.baseRechargeHaste", [&] { a->baseRechargeHaste = 0.2; }, [&] { a->baseRechargeHaste = oldRH; });
  // Signal Copy (lastSeenCast, copy) & post-use sell locks (usedLocks) on Player.
  const auto sampleProg = p0->programs[0]->prog;
  check("player.lastSeenCast[1]", [&] { p0->lastSeenCast.set(1, sampleProg); }, [&] { p0->lastSeenCast.set(1, base::none); });
  check(
      "player.usedLocks", [&] { p0->usedLocks.push(base::make<PlayerUsedLocks>({.prog = sampleProg, .until = w->tick + 100, .augments = {}})); },
      [&] { p0->usedLocks.setLength(0); });
  check(
      "player.copy",
      [&] {
        p0->copy = base::make<PlayerCopy>({.source = sampleProg,
                                           .rawProg = sampleProg,
                                           .budget = 450,
                                           .state = base::make<ProgramState>({.prog = sampleProg,
                                                                              .charges = 1,
                                                                              .fill = 0,
                                                                              .stage = 0,
                                                                              .recastUntil = 0,
                                                                              .live = base::none,
                                                                              .procAcc = 0,
                                                                              .nth = 0,
                                                                              .nextPeriodic = 0,
                                                                              .granted = true}),
                                           .until = w->tick + 120});
      },
      [&] { p0->copy = base::none; });
}

// ---- Invariant (i): Spec exclusion enforcement across registry and full catalogue ----

CL_TEST("invariant (i): spec-excluded mechanics are unreachable from registry and catalogue") {
  const auto s = scene();
  const auto rules = s->ctx->rules->programs;
  // 1. No permanent cover-piercing body sight (vis.true_sight in standing, toggle, or self-overlapping periodic).
  const base::Array<base::Ref<ProgramDef>> badTrueSights = {
      base::make<ProgramDef>(
          {.id = "ts1",
           .root = base::JsonObject{{"block", "act.passive"},
                                    {"standing", base::JsonArray{base::JsonObject{{"block", "vis.true_sight"}, {"radius", 10}, {"seconds", 5}}}}}}),
      base::make<ProgramDef>(
          {.id = "ts2",
           .root = base::JsonObject{{"block", "act.toggle"},
                                    {"while", base::JsonArray{base::JsonObject{{"block", "vis.true_sight"}, {"radius", 10}, {"seconds", 5}}}}}}),
      base::make<ProgramDef>(
          {.id = "ts3",
           .root =
               base::JsonObject{
                   {"block", "act.passive"},
                   {"standing", base::JsonArray{base::JsonObject{
                                    {"block", "wld.zone"},
                                    {"radius", 4},
                                    {"follow", true},
                                    {"side", "ally"},
                                    {"seconds", 1},
                                    {"interval", 1},
                                    {"effects", base::JsonArray{base::JsonObject{{"block", "vis.true_sight"}, {"radius", 10}, {"seconds", 5}}}}}}}}}),
      base::make<ProgramDef>(
          {.id = "ts4",
           .root =
               base::JsonObject{
                   {"block", "act.passive"},
                   {"trigger",
                    base::JsonObject{{"block", "trg.periodic"},
                                     {"seconds", 4},
                                     {"effects", base::JsonArray{base::JsonObject{{"block", "vis.true_sight"}, {"radius", 10}, {"seconds", 4}}}}}}}}),
      base::make<ProgramDef>(
          {.id = "ts5",
           .root = base::JsonObject{
               {"block", "act.passive"},
               {"trigger", base::JsonObject{{"block", "trg.periodic"},
                                            {"seconds", 10},
                                            {"effects", base::JsonArray{base::JsonObject{
                                                            {"block", "vis.true_sight"},
                                                            {"radius", 10},
                                                            {"seconds", 4},
                                                            {"scale", base::JsonObject{{"seconds", base::JsonObject{{"compute", 0.01}}}}}}}}}}}})};
  for (const auto& def : badTrueSights)
    test::equal(compileProgram(base::toJson(def), BLOCKS(), rules)->program, base::none, base::cat(def->id, " must be rejected"));
  // Walk scanner starter in catalogue: cannot switch to standing or toggle.
  const auto pc = s->ctx->pricing;
  const auto empty = base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}});
  const auto addScan = findStep(pc, empty, "add:scanner", DEFAULT_CATALOGUE());
  test::ok(addScan);
  test::equal(findStep(pc, addScan->build, "prog:scanner:root:act:act.passive.standing", DEFAULT_CATALOGUE()), base::none,
              "scanner cannot switch to standing");
  test::equal(findStep(pc, addScan->build, "prog:scanner:root:act:act.toggle", DEFAULT_CATALOGUE()), base::none, "scanner cannot switch to toggle");
  // 2. Pit boss Wrecker and Relay remain immune to camp command, charm, fear, taunt, and swap (while camp monsters are bounded-controllable).
  const auto ctx = createContext(loadMap("district"), loadBalance(), loadModes()["4v4"]);
  const auto world = createWorld(ctx, 42);
  const auto wrecker = world->entities.find([&](base::Ref<Entity> e) { return e->id == world->wrecker->entityId; });
  test::ok(wrecker, "pit Wrecker exists on District");
  wrecker->alive = true;
  wrecker->hp = wrecker->maxHp;
  const auto op0 = *world->entities.find([&](base::Ref<Entity> e) { return e->id == world->players[0]->entityId; });
  world->players[0]->credits = 1000000;
  const base::Array<base::Ref<ProgramDef>> bossTests = {
      active("ch", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 12},
                                     {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                     {"effects", base::JsonArray{base::JsonObject{{"block", "cc.charm"}, {"seconds", 3}}}}}}),
      active("fe", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 12},
                                     {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                     {"effects", base::JsonArray{base::JsonObject{{"block", "cc.fear"}, {"seconds", 3}}}}}}),
      active("ta", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 12},
                                     {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                     {"effects", base::JsonArray{base::JsonObject{{"block", "cc.taunt"}, {"seconds", 3}}}}}}),
      active("sw", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 12},
                                     {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                     {"effects", base::JsonArray{base::JsonObject{{"block", "mob.swap"}}}}}}),
      active("cm", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 12},
                                     {"affects", base::JsonArray{"neutral"}},
                                     {"effects", base::JsonArray{base::JsonObject{{"block", "msc.neutral_interaction"}, {"seconds", 6}}}}}})};
  test::equal(commitBuild(ctx, world, 0, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = bossTests})))->ok, true);
  for (const auto& ps : world->players[0]->programs) ps->charges = 1;
  op0->x = wrecker->x - 4;
  op0->y = wrecker->y;
  step(ctx, world);
  const double wx0 = wrecker->x;
  const double wy0 = wrecker->y;
  for (const auto& id : base::Array<std::string>{"ch", "fe", "ta", "sw", "cm"}) {
    submitCommand(ctx, world, 0, base::JsonObject{{"type", "cast"}, {"program", id}, {"target", wrecker->alias[0]}});
    for (double i = 0; i < 6; i++) step(ctx, world);
  }
  test::equal(wrecker->cc, 0, "pit boss Wrecker immune to charm/fear/taunt");
  test::equal(wrecker->team, 2, "pit boss Wrecker immune to commandeer");
  test::ok(base::abs(wrecker->x - wx0) < 0.01 && base::abs(wrecker->y - wy0) < 0.01, "pit boss Wrecker unmoved by swap/charm/fear/taunt");
  // 3. No Credit-creating blocks in the registry; chassis never shrinks below 0.5 m.
  test::equal(BLOCKS().get("msc.credits"), base::none, "credit generation excluded");
  test::ok(s->ctx->rules->augments["chassis"]->perLevel > 0, "chassis only grows");
  test::ok(s->ctx->rules->operative->radius >= 0.5, "base body radius >= 0.5 m");
}

// ---- Invariant (j): 8-player bounded entity growth soak across all entity-spawning blocks ----

CL_TEST("invariant (j): 8-player spam across all entity-spawning blocks stays bounded and spatial index retains zero removed entities") {
  const auto ctx = createContext(loadMap("district"), loadBalance(), loadModes()["4v4"]);
  const auto world = createWorld(ctx, 2026);
  const base::Array<base::Ref<ProgramDef>> spawners = {
      active("line",
             {base::JsonObject{{"block", "del.line"},
                               {"range", 30},
                               {"width", 1},
                               {"speed", 6},
                               {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 5}}}}}},
             base::JsonObject{{"charges", rchTime(0.5)}}),
      active("hom",
             {base::JsonObject{{"block", "del.target_enemy"},
                               {"range", 20},
                               {"speed", 5},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 5}}}}}},
             base::JsonObject{{"charges", rchTime(0.5)}}),
      active("wall", {base::JsonObject{{"block", "wld.wall"}, {"range", 10}, {"width", 6}, {"seconds", 6}, {"integrity", 0}}},
             base::JsonObject{{"charges", rchTime(0.5)}}),
      active("cage", {base::JsonObject{{"block", "wld.enclosure"}, {"range", 10}, {"radius", 3}, {"seconds", 6}, {"integrity", 0}}},
             base::JsonObject{{"charges", rchTime(0.5)}}),
      active("dec", {base::JsonObject{{"block", "wld.decoy"}, {"distance", 6}, {"seconds", 6}, {"integrity", 100}}},
             base::JsonObject{{"charges", rchTime(0.5)}}),
      active("tur",
             {base::JsonObject{{"block", "wld.turret"},
                               {"range", 6},
                               {"attackRange", 6},
                               {"integrity", 100},
                               {"amount", 10},
                               {"aps", 1},
                               {"seconds", 10},
                               {"maxActive", 3}}},
             base::JsonObject{{"charges", rchTime(0.5)}}),
      active("smk", {base::JsonObject{{"block", "wld.smoke"}, {"range", 10}, {"radius", 3}, {"seconds", 6}}},
             base::JsonObject{{"charges", rchTime(0.5)}}),
      active("br", {base::JsonObject{{"block", "ter.brush"}, {"range", 10}, {"radius", 2}, {"seconds", 10}, {"maxActive", 3}}},
             base::JsonObject{{"charges", rchTime(0.5)}}),
      active("eye",
             {base::JsonObject{{"block", "vis.remote_view"}, {"range", 10}, {"vision", 8}, {"seconds", 10}, {"integrity", 100}, {"maxActive", 4}}},
             base::JsonObject{{"charges", rchTime(0.5)}}),
      active("bar", {base::JsonObject{{"block", "def.projectile_block"}, {"range", 6}, {"radius", 2}, {"seconds", 5}, {"integrity", 0}}},
             base::JsonObject{{"charges", rchTime(0.5)}}),
      active("dly",
             {base::JsonObject{{"block", "del.delay"},
                               {"seconds", 3},
                               {"repeat", 4},
                               {"interval", 0.5},
                               {"then", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 20}, {"seconds", 1}}}}}},
             base::JsonObject{{"charges", rchTime(0.5)}}),
      base::make<ProgramDef>({.id = "sns",
                              .root = base::JsonObject{{"block", "act.passive"},
                                                       {"standing", base::JsonArray{base::JsonObject{{"block", "wld.sensor"},
                                                                                                     {"count", 4},
                                                                                                     {"vision", 6},
                                                                                                     {"distance", 2},
                                                                                                     {"integrity", 100},
                                                                                                     {"speed", 8},
                                                                                                     {"orbitSeconds", 6}}}}}})};
  for (double seat = 0; seat < world->players.length(); seat++) {
    const auto build = base::make<BuildRequest>({.augments = {}, .programs = spawners});
    world->players[seat]->credits = buildPrice(ctx, base::toJson(build));
    const auto commit = commitBuild(ctx, world, seat, base::toJson(build));
    test::ok(commit->ok, base::cat("seat ", seat, " spawners refused (", commit->reason.orElse("null"), "): ", commit->errors.join(" | ")));
    const auto op = *world->entities.find([&](base::Ref<Entity> e) { return e->id == world->players[seat]->entityId; });
    op->x = seat < 4 ? 75 + seat * 2 : 90 + (seat - 4) * 2;
    op->y = 41;
  }
  double peakEntities = 0;
  for (double t = 0; t < 180; t++) {
    if (base::mod(t, 3) == 0) {
      const double idx = base::mod(t / 3, spawners.length() - 1);
      const auto id = spawners[idx]->id;
      for (double seat = 0; seat < world->players.length(); seat++) {
        const auto foe = *world->entities.find([&](base::Ref<Entity> e) { return e->id == world->players[seat < 4 ? 4 : 0]->entityId; });
        const auto cmd = id == "hom" ? base::JsonObject{{"type", "cast"}, {"program", id}, {"target", foe->alias[seat < 4 ? 0 : 1]}}
                                     : base::JsonObject{{"type", "cast"}, {"program", id}, {"x", foe->x}, {"y", foe->y}};
        submitCommand(ctx, world, seat, cmd);
      }
    }
    step(ctx, world);
    if (world->entities.length() > peakEntities) peakEntities = world->entities.length();
    // Per-seat hard caps hold at every tick.
    const double projCount =
        world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::projectile && !e->removed && e->obj != base::none; })
            .length();
    const double summonCount = world->entities.filter([&](base::Ref<Entity> e) { return e->isSummon && e->alive && !e->removed; }).length();
    const double nonStandingZones =
        world->entities
            .filter([&](base::Ref<Entity> e) {
              return e->kind == EntityKind::zone && !e->removed && e->obj && e->obj->is<ZoneObject>() && !e->obj->as<ZoneObject>()->exec->standing;
            })
            .length();
    test::ok(projCount <= world->players.length() * MAX_PROJECTILES_PER_SEAT, base::cat("projectiles capped: ", projCount));
    test::ok(summonCount <= world->players.length() * MAX_SUMMONS_PER_SEAT, base::cat("summons capped: ", summonCount));
    test::ok(nonStandingZones <= world->players.length() * (MAX_ZONES_PER_SEAT + 12), base::cat("zones bounded: ", nonStandingZones));
    test::ok(world->fxDelayed.length() <= world->players.length() * MAX_DELAYED_PER_SEAT,
             base::cat("delayed queue bounded: ", world->fxDelayed.length()));
  }
  test::ok(peakEntities < 600, base::cat("8-player spam peak entities strictly bounded: ", peakEntities));
  // Let all finite spawns expire and verify zero removed entities remain pinned in spatial buckets.
  for (double t = 0; t < 480; t++) step(ctx, world);
  double stalePinned = 0;
  for (const auto& bucket : world->spatial->buckets) {
    for (const auto& e : bucket)
      if (e && e->removed) stalePinned++;
  }
  test::equal(stalePinned, 0, "spatial index must not retain references to removed entities");
}

// ---- Invariant (k): 24-Program buildCatalogue, findStep, and quoteBuild latency + parity ----

CL_TEST("invariant (k): 24-Program buildCatalogue, findStep, and quoteBuild stay fast and price-identical") {
  const auto s = scene();
  s->world->players[0]->credits = 10'000'000;
  const auto pc = s->ctx->pricing;
  const auto deep = base::make<BuildRequest>(
      {.augments = {{"weapon", 5}, {"compute", 5}, {"integrity", 5}},
       .programs = DEFAULT_CATALOGUE()->programs.slice(0, 24).map([&](base::Ref<CatalogueProgramEntry> p) { return p->def; })});
  // Warm up JIT twice so cold-compile variance does not skew parallel test runs.
  buildCatalogue(pc, deep, DEFAULT_CATALOGUE());
  buildCatalogue(pc, deep, DEFAULT_CATALOGUE());
  const double t0 = base::nowMs();
  const auto cat = buildCatalogue(pc, deep, DEFAULT_CATALOGUE());
  const double catMs = base::nowMs() - t0;
  const double t1 = base::nowMs();
  const auto stepHit = findStep(pc, deep, "stat:weapon:up", DEFAULT_CATALOGUE());
  const double findMs = base::nowMs() - t1;
  const double t2 = base::nowMs();
  const auto q = quoteBuild(s->ctx, s->world, 0, base::toJson(deep));
  const double quoteMs = base::nowMs() - t2;
  test::ok(stepHit != base::none, "findStep locates stat:weapon:up");
  test::equal(q->ok, true, "24-Program build quotes cleanly");
  test::ok(catMs < test::timeLimit(600), base::cat("24-Program buildCatalogue within budget: ", base::toFixed(catMs, 1), " ms"));
  test::ok(findMs < test::timeLimit(50), base::cat("24-Program findStep within budget: ", base::toFixed(findMs, 1), " ms"));
  test::ok(quoteMs < test::timeLimit(50), base::cat("24-Program quoteBuild within budget: ", base::toFixed(quoteMs, 1), " ms"));
  // Verify exact price parity between incremental buildCatalogue (including fast-path universal scaling steps) and standalone buildPrice.
  const auto sampled = base::Array<base::Ref<CatalogueStep>>{*cat->stats[0]->up}
                           .concat(cat->programs.slice(0, 6).flatMap([&](base::Ref<ProgramCatalogue> p) { return p->steps.slice(0, 2); }))
                           .concat(cat->programs.slice(0, 6).flatMap([&](base::Ref<ProgramCatalogue> p) {
                             return p->steps.filter([&](base::Ref<CatalogueStep> st) { return st->kind == StepKind::scaling; }).slice(0, 2);
                           }));
  for (const auto& st : sampled)
    test::equal(st->price, buildPrice(s->ctx, base::toJson(st->build)), base::cat("incremental price parity for ", st->id));
}

// ---- Compound displacement & signature interaction fuzz ----

CL_TEST(
    R"(simultaneous carry_ally, swap, banish, enclosure, rewind, revive, portal, and terrain_pass near walls stay finite, bounded, and deterministic)") {
  const auto runTrial = [&](double seed) {
    const auto rng = mulberry32(seed);
    const auto s = scene();
    const auto ops = base::Array<double>{0, 1, 2, 3}.map([&](double seat) { return operative(s, seat); });
    const base::Array<base::Ref<ProgramDef>> kit = {
        active("carry", {base::JsonObject{{"block", "del.target_ally"},
                                          {"range", 14},
                                          {"includeSelf", false},
                                          {"effects", base::JsonArray{base::JsonObject{{"block", "mob.carry_ally"}, {"speed", 40}}}}}}),
        active("swap", {base::JsonObject{
                           {"block", "del.target_enemy"}, {"range", 14}, {"effects", base::JsonArray{base::JsonObject{{"block", "mob.swap"}}}}}}),
        active("banish", {base::JsonObject{{"block", "del.target_enemy"},
                                           {"range", 14},
                                           {"effects", base::JsonArray{base::JsonObject{{"block", "cc.banish"}, {"seconds", 1}}}}}}),
        active("cage", {base::JsonObject{{"block", "wld.enclosure"}, {"range", 12}, {"radius", 2.5}, {"seconds", 2}, {"integrity", 0}}}),
        active("rewind", {base::JsonObject{{"block", "def.rewind"}, {"seconds", 1.5}, {"keepHigherHp", true}}}),
        active("revive", {base::JsonObject{{"block", "def.revive"}, {"seconds", 3}, {"delay", 1.5}, {"hpPct", 0.5}}}),
        active("portal",
               {base::JsonObject{{"block", "mob.portal"}, {"range", 12}, {"radius", 1.5}, {"seconds", 4}, {"twoWay", true}, {"bothTeams", true}}}),
        active("phase", {base::JsonObject{{"block", "mob.terrain_pass"}, {"seconds", 1.5}}}),
        active("push",
               {base::JsonObject{{"block", "del.nova"},
                                 {"radius", 6},
                                 {"effects", base::JsonArray{base::JsonObject{{"block", "cc.knockback"}, {"distance", 6}, {"speed", 40}},
                                                             base::JsonObject{{"block", "dmg.direct"}, {"amount", 900}, {"type", "override"}}}}}})};
    for (double seat = 0; seat < 4; seat++) {
      equip(s, seat, kit);
      // Place near the top lane wall (y ~ 14.5) so wall/boundary collisions happen on every trial.
      place(s, ops[seat], 36 + seat * 2.5, 15.2 + base::mod(seat, 2) * 1.2);
    }
    run(s, 35);  // build rewind history
    const auto ids = kit.map([&](base::Ref<ProgramDef> k) { return k->id; });
    for (double burst = 0; burst < 4; burst++) {
      for (double seat = 0; seat < 4; seat++) {
        recharge(s, seat);
        const auto progId = pick(rng, ids);
        const auto ally = ops[seat < 2 ? 1 - seat : 5 - seat];
        const auto foe = ops[seat < 2 ? 2 + base::mod(seat, 2) : base::mod(seat, 2)];
        const double team = seat < 2 ? 0 : 1;
        const double aimX = 35 + rng() * 14;
        const double aimY = 12 + rng() * 10;
        if (progId == "carry")
          submitCommand(s->ctx, s->world, seat, base::JsonObject{{"type", "cast"}, {"program", progId}, {"target", ally->alias[team]}});
        else if (progId == "swap" || progId == "banish")
          submitCommand(s->ctx, s->world, seat, base::JsonObject{{"type", "cast"}, {"program", progId}, {"target", foe->alias[team]}});
        else
          submitCommand(s->ctx, s->world, seat, base::JsonObject{{"type", "cast"}, {"program", progId}, {"x", aimX}, {"y", aimY}});
      }
      run(s, 15);
      for (const auto& op : ops) {
        test::ok(base::isFinite(op->x) && base::isFinite(op->y) && base::isFinite(op->hp), base::cat("finite state for seat ", op->seat));
        test::ok(op->x >= 0 && op->x <= s->ctx->grid->width && op->y >= 0 && op->y <= s->ctx->grid->height,
                 base::cat("in map bounds for seat ", op->seat));
      }
    }
    // After all terrain_pass & displacements settle, every alive Operative must stand on legal nav ground.
    run(s, 75);
    for (const auto& op : ops)
      if (op->alive) test::equal(isNav(s->ctx->grid, op->x, op->y, op->radius), true, base::cat("seat ", op->seat, " settled on valid nav ground"));
    return hashWorld(s->world);
  };
  for (double seed = 101; seed <= 120; seed++) {
    const auto h1 = runTrial(seed);
    const auto h2 = runTrial(seed);
    test::equal(h1, h2, base::cat("compound displacement fuzz seed ", seed, " must be 100% deterministic"));
  }
}

}  // namespace cl::sim
