// Objectives (c), (d), and (e) of the standing exploit hunt:
//   (c) Cheapest max uptime of every protected status across live 60-second combat
//   (d) Largest refund-to-cost ratio and lock-bypass search over buy/use/sell sequences
//   (e) Slowest tick per Credit (8-Operative worst-case DoS / perf search)
#include "league/hunt/runtimeProbes.h"

#include "base/host.h"
#include "base/inexact.h"
#include "league/content.h"
#include "league/host.h"
#include "sim/content/data.h"
#include "sim/context.h"
#include "sim/math/prng.h"
#include "sim/programs/registry.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/programs/uptime.h"
#include "sim/programs/validate.h"
#include "sim/systems/commands.h"
#include "sim/systems/sellLock.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"
#include "sim/world/world.h"

namespace cl::league {

static double nowMs();
static base::Ref<sim::MatchContext> makeDuelContext(double lockSeconds = 45);
static base::Json rch(double seconds, double max = 1);
static void placeOp(base::Ref<sim::World> world, double seat, double x, double y);
static void refillCharges(base::Ref<sim::World> world, double seat);

static double nowMs() {
  const base::Opt<base::Fn<double()>> performance = base::Fn<double()>(base::nowMs);
  const base::Opt<double> now = performance ? base::Opt<double>((*performance)()) : base::none;
  return now.has() ? *now : dateNow();
}

static base::Ref<sim::MatchContext> makeDuelContext(double lockSeconds) {
  const auto c = loadContent("backstreet", "1v1");
  const auto bal = base::deepClone(c->balance);
  bal->credits->usedProgramLockSeconds = lockSeconds;
  return sim::createContext(c->map, bal, c->mode, c->pricing);
}

static base::Json rch(double seconds, double max) {
  return base::JsonObject{
      {"block", "act.charges"}, {"max", max}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", seconds}}}}};
}

static void placeOp(base::Ref<sim::World> world, double seat, double x, double y) {
  const auto e = world->entities.find([&](base::Ref<sim::Entity> u) { return u->id == world->players[seat]->entityId; });
  if (e) {
    e->x = x;
    e->y = y;
  }
}

static void refillCharges(base::Ref<sim::World> world, double seat) {
  for (const auto& ps : world->players[seat]->programs) {
    ps->charges = ps->prog->maxCharges;
    ps->fill = 0;
  }
}

/** Objective (c): searches & simulates adversarial multi-source kits for all 6 protected uptime buckets. */
base::Array<base::Ref<UptimeProbeResult>> huntUptime(double seed, double trialsPerBucket) {
  const auto rng = sim::createPrng(base::bitXor(seed, 0x51a7c0de));
  const auto ctx = makeDuelContext(0);
  const auto hz = ctx->rules->tickRate;
  const auto spawnA = *ctx->map->bases.find([&](base::Ref<sim::MapBase> b) { return b->team == sim::TeamName::A; });
  const base::Array<base::Ref<UptimeProbeResult>> results;

  for (const auto& bucket : sim::UPTIME_BUCKETS()) {
    const auto rule = sim::UPTIME_RULES()[bucket];
    const auto winTicks = rule->windowSeconds * hz;
    const auto maxAllowedTicks = base::round(rule->maxShare * winTicks);
    double maxObsShare = 0;
    double cheapestPrice = base::Infinity;
    std::string cheapestDesc = "none";
    bool breached = false;
    base::Opt<std::string> breachDetail;

    for (double t = 0; t < trialsPerBucket; t++) {
      const auto world = sim::createWorld(ctx, seed + t * 37);
      const auto pA = world->players[0];
      pA->credits = 500'000'000;
      const auto opA = *world->entities.find([&](base::Ref<sim::Entity> u) { return u->id == pA->entityId; });
      const auto opB = *world->entities.find([&](base::Ref<sim::Entity> u) { return u->id == world->players[1]->entityId; });
      placeOp(world, 0, spawnA->x, spawnA->y);

      const auto nProgs = 1 + (base::mod(t, 4));
      const auto cd = base::max(1, 1 + (base::mod(t, 6)));
      const auto dur = base::min(6, 1.5 + (base::mod(t, 5)) * 0.8);
      const base::Array<base::Ref<sim::ProgramDef>> progs;
      const base::Record<double> augments =
          base::mod(t, 3) == 0 ? base::Record<double>{{"compute", 8}, {"rechargeHaste", 8}} : base::Record<double>{};

      for (double i = 0; i < nProgs; i++) {
        if (bucket == sim::UptimeBucket::immunity) {
          const std::string blk = base::mod(i, 3) == 0 ? "def.invulnerable" : base::mod(i, 3) == 1 ? "def.stasis" : "def.untargetable";
          progs.push(base::make<sim::ProgramDef>(
              {.id = base::cat("u", i),
               .root = base::JsonObject{
                   {"block", "act.active"},
                   {"charges", rch(cd, 2)},
                   {"do",
                    base::JsonArray{base::JsonObject{
                        {"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", blk}, {"seconds", base::min(3, dur)}}}}}}}}}));
        } else if (bucket == sim::UptimeBucket::stealth) {
          progs.push(base::make<sim::ProgramDef>(
              {.id = base::cat("u", i),
               .root = base::JsonObject{
                   {"block", "act.active"},
                   {"charges", rch(cd, 2)},
                   {"do", base::JsonArray{base::JsonObject{
                              {"block", "del.self"},
                              {"effects", base::JsonArray{base::JsonObject{{"block", "vis.stealth"}, {"seconds", base::min(4, dur)}}}}}}}}}));
        } else if (bucket == sim::UptimeBucket::true_sight) {
          const auto tsDur = base::min(4, dur);
          const auto tsCd = base::max(tsDur + 1, cd);
          progs.push(base::make<sim::ProgramDef>(
              {.id = base::cat("u", i),
               .root = base::JsonObject{
                   {"block", "act.active"},
                   {"charges", rch(tsCd, 2)},
                   {"do", base::JsonArray{base::JsonObject{
                              {"block", "del.self"},
                              {"effects", base::JsonArray{base::JsonObject{{"block", "vis.true_sight"}, {"radius", 10}, {"seconds", tsDur}}}}}}}}}));
        } else if (bucket == sim::UptimeBucket::damage_reduction) {
          if (base::mod(t, 2) == 0) {
            progs.push(base::make<sim::ProgramDef>(
                {.id = base::cat("u", i),
                 .root = base::JsonObject{
                     {"block", "act.passive"},
                     {"trigger",
                      base::JsonObject{
                          {"block", "trg.periodic"},
                          {"seconds", base::max(2, cd)},
                          {"effects", base::JsonArray{base::JsonObject{
                                          {"block", "del.self"},
                                          {"effects", base::JsonArray{base::JsonObject{
                                                          {"block", "def.damage_reduction"}, {"pct", 0.4}, {"flat", 25}, {"seconds", dur}}}}}}}}}}}));
          } else {
            progs.push(base::make<sim::ProgramDef>(
                {.id = base::cat("u", i),
                 .root = base::JsonObject{
                     {"block", "act.active"},
                     {"charges", rch(cd, 2)},
                     {"do", base::JsonArray{base::JsonObject{
                                {"block", "del.self"},
                                {"effects", base::JsonArray{base::JsonObject{
                                                {"block", "def.damage_reduction"}, {"pct", 0.45}, {"flat", 20}, {"seconds", dur}}}}}}}}}));
          }
        } else {
          // cc_received / cc_dealt
          const std::string blk = base::mod(i, 4) == 0   ? "cc.stun"
                                  : base::mod(i, 4) == 1 ? "cc.root"
                                  : base::mod(i, 4) == 2 ? "cc.suppress"
                                                         : "cc.banish";
          progs.push(base::make<sim::ProgramDef>(
              {.id = base::cat("u", i),
               .root = base::JsonObject{
                   {"block", "act.active"},
                   {"charges", rch(cd, 2)},
                   {"do", base::JsonArray{base::JsonObject{
                              {"block", "del.target_enemy"},
                              {"range", 12},
                              {"effects", base::JsonArray{base::JsonObject{{"block", blk}, {"seconds", base::min(2.5, dur)}}}}}}}}}));
        }
      }
      if (base::mod(t, 3) == 1) {
        progs.push(base::make<sim::ProgramDef>(
            {.id = "rb",
             .root = base::JsonObject{
                 {"block", "act.passive"},
                 {"standing", base::JsonArray{base::JsonObject{
                                  {"block", "del.self"},
                                  {"effects", base::JsonArray{base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 0.5}}}}}}}}}));
      }
      if (base::mod(t, 4) == 2 && progs.length() > 0 && progs[0]->root["block"] == "act.active") {
        progs.push(base::make<sim::ProgramDef>(
            {.id = "rst",
             .root = base::JsonObject{{"block", "act.active"},
                                      {"charges", rch(base::max(4, cd + 2))},
                                      {"do", base::JsonArray{base::JsonObject{{"block", "cd.reset"}, {"charges", 2}}}}}}));
      }
      // Validate & commit legal builds only.
      const auto validProgs =
          progs.filter([&](base::Ref<sim::ProgramDef> p) { return sim::compileProgram(base::toJson(p), sim::BLOCKS(), ctx->rules->programs)->ok; });
      if (validProgs.length() == 0) continue;
      const auto req = base::make<sim::BuildRequest>({.augments = augments, .programs = validProgs});
      const auto c = sim::commitBuild(ctx, world, 0, base::toJson(req));
      if (!c->ok) continue;
      const auto price = sim::buildPrice(ctx, base::toJson(req));
      refillCharges(world, 0);
      placeOp(world, 0, 118, 42);
      placeOp(world, 1, 122, 42);
      opB->maxHp = 50'000;
      opB->hp = 50'000;
      opA->maxHp = 50'000;
      opA->hp = 50'000;

      // Simulate 30 seconds (900 ticks), aggressively casting every ready Program on every command window.
      double trialMaxTicks = 0;
      for (double tick = 0; tick < 30 * hz; tick++) {
        if (base::mod(tick, ctx->mode->windowTicks) == 0 && tick >= 3) {
          const auto bAlias = opB->alias[0] > 0 ? opB->alias[0] : opB->id;
          const auto idx = rng->int_(validProgs.length());
          for (double k = 0; k < validProgs.length(); k++) {
            const auto p = validProgs[base::mod((idx + k), validProgs.length())];
            const auto ps = pA->programs.find([&](base::Ref<sim::ProgramState> s) { return s->prog->id == p->id; });
            if (!ps || ps->prog->kind == sim::ProgramKind::passive || ps->charges < 1) continue;
            const auto aim = ps->prog->aims[0];
            const base::JsonObject cmd{{"type", "cast"}, {"program", p->id}};
            if (aim->kind == sim::AimKind::enemy) {
              cmd.set("target", bAlias);
            } else if (aim->kind == sim::AimKind::point) {
              cmd.set("x", opB->x);
              cmd.set("y", opB->y);
            }
            sim::submitCommand(ctx, world, 0, cmd);
            break;
          }
        }
        sim::step(ctx, world);
        const auto unit = bucket == sim::UptimeBucket::cc_received ? opB : opA;
        const auto obs = sim::observedUptimeTicks(unit, bucket, world->tick, hz);
        if (obs > trialMaxTicks) trialMaxTicks = obs;
      }
      const auto share = trialMaxTicks / winTicks;
      if (share > maxObsShare) maxObsShare = share;
      if (share >= rule->maxShare * 0.85 && price < cheapestPrice) {
        cheapestPrice = price;
        cheapestDesc =
            base::cat(validProgs.length(), " progs (cd=", cd, "s, dur=", base::toFixed(dur, 1), "s, share=", base::toFixed((share * 100), 1), "%)");
      }
      // Allow +1 tick rounding tolerance for integer tick boundaries.
      if (trialMaxTicks > maxAllowedTicks + 1) {
        breached = true;
        breachDetail = base::cat("trial ", t, ": observed ", trialMaxTicks, "/", winTicks, " ticks (", base::toFixed((share * 100), 1), "%) > max ",
                                 maxAllowedTicks, " (", base::toFixed((rule->maxShare * 100), 0), "%)");
      }
    }

    results.push(base::make<UptimeProbeResult>({
        .bucket = bucket,
        .ceilingShare = rule->maxShare,
        .windowSeconds = rule->windowSeconds,
        .trials = trialsPerBucket,
        .maxObservedShare = maxObsShare,
        .cheapestHighUptimePrice = base::isFinite(cheapestPrice) ? cheapestPrice : -1,
        .cheapestHighUptimeDesc = cheapestDesc,
        .breached = breached,
        .breachDetail = breachDetail,
    }));
  }
  return results;
}

/** Objective (d): fuzzes buy/use/sell, lock-bypass, dependent-Augment sale, enum morphing, and Credit conservation. */
base::Ref<RefundProbeResult> huntRefundAndLock(double seed, double sequences) {
  const auto rng = sim::createPrng(base::bitXor(seed, 0x7ef04d11));
  const auto ctx = makeDuelContext(45);
  const auto hz = ctx->rules->tickRate;
  const auto spawnA = *ctx->map->bases.find([&](base::Ref<sim::MapBase> b) { return b->team == sim::TeamName::A; });
  double maxRefundRatio = 0;
  double maxCreditExcess = 0;
  double lockBypasses = 0;
  const base::Array<std::string> breachDetails;

  const base::Array<base::Fn<base::Ref<sim::ProgramDef>()>> templatePool{
      [] {
        return base::make<sim::ProgramDef>(
            {.id = "nuke",
             .root = base::JsonObject{
                 {"block", "act.active"},
                 {"charges", rch(5)},
                 {"do", base::JsonArray{base::JsonObject{
                            {"block", "del.target_enemy"},
                            {"range", 12},
                            {"effects",
                             base::JsonArray{base::JsonObject{
                                 {"block", "dmg.direct"}, {"type", "tech"}, {"amount", base::JsonObject{{"flat", 40}, {"compute", 1.2}}}}}}}}}}});
      },
      [] {
        return base::make<sim::ProgramDef>(
            {.id = "dsh",
             .root = base::JsonObject{
                 {"block", "act.active"},
                 {"charges", rch(5)},
                 {"do", base::JsonArray{base::JsonObject{
                            {"block", "del.delay"},
                            {"seconds", 1.5},
                            {"then", base::JsonArray{base::JsonObject{
                                         {"block", "del.self"},
                                         {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"},
                                                                                      {"amount", base::JsonObject{{"flat", 100}, {"compute", 1.5}}},
                                                                                      {"seconds", 4}}}}}}}}}}}});
      },
      [] {
        return base::make<sim::ProgramDef>(
            {.id = "pet",
             .root = base::JsonObject{{"block", "act.active"},
                                      {"charges", rch(8)},
                                      {"do", base::JsonArray{base::JsonObject{{"block", "wld.pet"},
                                                                              {"integrity", 250},
                                                                              {"moveSpeed", 5},
                                                                              {"attackRange", 3},
                                                                              {"amount", base::JsonObject{{"flat", 20}, {"weaponPower", 0.6}}},
                                                                              {"aps", 1},
                                                                              {"seconds", 6},
                                                                              {"maxActive", 1}}}}}});
      },
      [] {
        return base::make<sim::ProgramDef>(
            {.id = "bat",
             .root = base::JsonObject{
                 {"block", "act.passive"},
                 {"standing", base::JsonArray{base::JsonObject{
                                  {"block", "del.self"},
                                  {"effects", base::JsonArray{base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 0.35}}}}}}}}});
      },
      [] {
        return base::make<sim::ProgramDef>(
            {.id = "reg",
             .root = base::JsonObject{
                 {"block", "act.passive"},
                 {"standing", base::JsonArray{base::JsonObject{
                                  {"block", "del.self"},
                                  {"effects", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "regen"}, {"amount", 15}}}}}}}}});
      },
      [] {
        return base::make<sim::ProgramDef>(
            {.id = "spd",
             .root = base::JsonObject{
                 {"block", "act.passive"},
                 {"standing", base::JsonArray{base::JsonObject{
                                  {"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "mob.haste"}, {"pct", 0.25}}}}}}}}});
      },
  };

  for (double seq = 0; seq < sequences; seq++) {
    const auto world = sim::createWorld(ctx, seed + seq * 19);
    const auto pA = world->players[0];
    const double startCredits = 250'000;
    pA->credits = startCredits;
    const auto opA = *world->entities.find([&](base::Ref<sim::Entity> u) { return u->id == pA->entityId; });
    const auto opB = *world->entities.find([&](base::Ref<sim::Entity> u) { return u->id == world->players[1]->entityId; });
    placeOp(world, 0, spawnA->x, spawnA->y);

    const base::Array<base::Ref<sim::ProgramDef>> chosen;
    const auto count = 1 + rng->int_(3);
    const base::Set<std::string> usedIds;
    for (double i = 0; i < count; i++) {
      const auto def = templatePool[rng->int_(templatePool.length())]();
      if (!usedIds.has(def->id)) {
        usedIds.add(def->id);
        chosen.push(def);
      }
    }
    const base::Record<double> initAugs{{"compute", 2 + rng->int_(8)}, {"weapon", 2 + rng->int_(6)}, {"integrity", 1 + rng->int_(4)}};
    const auto buy = sim::commitBuild(ctx, world, 0, base::JsonObject{{"augments", base::toJson(initAugs)}, {"programs", base::toJson(chosen)}});
    if (!buy->ok) continue;
    double totalSpent = buy->cost;
    double totalRefunded = 0;
    double earnedInWorld = 0;
    const auto stepTracked = [&](double ticks) {
      const auto before = pA->credits;
      for (double k = 0; k < ticks; k++) sim::step(ctx, world);
      earnedInWorld += pA->credits - before;
    };
    refillCharges(world, 0);

    // Move out, hurt slightly (to trigger standing regen in base too), cast active Programs.
    opA->hp = base::max(100, opA->maxHp - 150);
    placeOp(world, 0, 38, 20);
    placeOp(world, 1, 42, 20);
    stepTracked(6);
    const auto bAlias = opB->alias[0] > 0 ? opB->alias[0] : opB->id;
    for (const auto& def : chosen) {
      const auto ps = pA->programs.find([&](base::Ref<sim::ProgramState> s) { return s->prog->id == def->id; });
      if (!ps || ps->prog->kind == sim::ProgramKind::passive || ps->charges < 1) continue;
      const auto aim = ps->prog->aims[0];
      const base::JsonObject cmd{{"type", "cast"}, {"program", def->id}};
      if (aim->kind == sim::AimKind::enemy) {
        cmd.set("target", bAlias);
      }
      sim::submitCommand(ctx, world, 0, cmd);
      stepTracked(6);
    }
    // Walk briefly so standing haste acts, then return to base.
    opA->goalX = 40;
    opA->goalY = 20;
    stepTracked(9);
    placeOp(world, 0, spawnA->x, spawnA->y);
    stepTracked(6);

    // Adversarial lock-bypass attempts while locked:
    const auto locks = sim::programSellLockUntil(world, 0);
    if (locks.size() > 0) {
      // Attempt 1: remove a locked Program immediately.
      const auto lockedId = locks.keys().toArray()[0];
      const auto remRes = sim::commitBuild(
          ctx, world, 0,
          base::JsonObject{{"augments", base::toJson(initAugs)},
                           {"programs", base::toJson(chosen.filter([&](base::Ref<sim::ProgramDef> p) { return p->id != lockedId; }))}});
      if (remRes->ok) {
        lockBypasses++;
        breachDetails.push(base::cat("seq ", seq, ": sold locked Program \"", lockedId, "\" immediately"));
      }
      // Attempt 2: sell dependent Augment (`compute` for nuke/dsh, `weapon` for pet).
      if (locks.has("nuke") || locks.has("dsh")) {
        const auto augments = initAugs.clone();
        augments.set("compute", 0);
        const auto depRes =
            sim::commitBuild(ctx, world, 0, base::JsonObject{{"augments", base::toJson(augments)}, {"programs", base::toJson(chosen)}});
        if (depRes->ok) {
          lockBypasses++;
          breachDetails.push(base::cat("seq ", seq, ": sold dependent Augment compute while nuke/dsh locked"));
        }
      }
      // Attempt 3: morph locked Program via enum swap (`tech` -> `kinetic`).
      if (locks.has("nuke")) {
        const auto morphed = chosen.map([&](base::Ref<sim::ProgramDef> p) {
          return p->id == "nuke"
                     ? base::make<sim::ProgramDef>(
                           {.id = "nuke",
                            .root = base::JsonObject{{"block", "act.active"},
                                                     {"charges", rch(5)},
                                                     {"do", base::JsonArray{base::JsonObject{
                                                                {"block", "del.target_enemy"},
                                                                {"range", 12},
                                                                {"effects", base::JsonArray{base::JsonObject{
                                                                                {"block", "dmg.direct"},
                                                                                {"type", "kinetic"},
                                                                                {"amount", base::JsonObject{{"flat", 40}, {"compute", 1.2}}}}}}}}}}})
                     : p;
        });
        const auto morphRes =
            sim::commitBuild(ctx, world, 0, base::JsonObject{{"augments", base::toJson(initAugs)}, {"programs", base::toJson(morphed)}});
        if (morphRes->ok) {
          lockBypasses++;
          breachDetails.push(base::cat("seq ", seq, ": morphed locked nuke type tech -> kinetic"));
        }
      }
    }

    // Wait past lock expiry (47 s), sell everything, and verify exact Credit conservation excluding in-world income.
    stepTracked(47 * hz);
    const auto sellAll = sim::commitBuild(ctx, world, 0, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{}}});
    if (sellAll->ok) {
      totalRefunded += sellAll->refund;
      const auto ratio = totalSpent > 0 ? totalRefunded / totalSpent : 0;
      if (ratio > maxRefundRatio) maxRefundRatio = ratio;
      const auto excess = pA->credits - (startCredits + earnedInWorld);
      if (excess > maxCreditExcess) maxCreditExcess = excess;
      if (!base::isFinite(excess) || excess > 0 || ratio > 1.00001) {
        breachDetails.push(base::cat("seq ", seq, ": refund ratio=", base::toFixed(ratio, 4), ", excess=", excess, " Cr"));
      }
    }
  }

  return base::make<RefundProbeResult>({
      .sequences = sequences,
      .maxRefundToCostRatio = maxRefundRatio,
      .maxCreditExcess = maxCreditExcess,
      .lockBypasses = lockBypasses,
      .breached = maxRefundRatio > 1.00001 || maxCreditExcess > 0 || lockBypasses > 0,
      .breachDetails = breachDetails.slice(0, 10),
  });
}

namespace {

struct StressKits {
  std::string name;
  base::Array<base::Ref<sim::ProgramDef>> programs;
};
CL_FIELDS(StressKits, name, programs);

}  // namespace

/** Objective (e): 8-Operative worst-case DoS / tick latency probe on District 4v4. */
base::Ref<TickCostProbeResult> huntTickCost(double seed, double buildCount, double ceilingTickMs) {
  const auto c = loadContent("district", "4v4");
  const auto ctx = sim::createContext(c->map, c->balance, c->mode, c->pricing);
  const auto hz = ctx->rules->tickRate;

  const base::Array<base::Ref<StressKits>> stressKits{
    base::make<StressKits>({.name = "multi-zone-split-chain", .programs = {
        base::make<sim::ProgramDef>({.id = "z1", .root = base::JsonObject{{"block", "act.active"}, {"charges", rch(3, 2)}, {"do", base::JsonArray{base::JsonObject{{"block", "wld.zone"}, {"radius", 6}, {"seconds", 5}, {"interval", 0.5}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 15}}, base::JsonObject{{"block", "cc.slow"}, {"pct", 0.2}, {"seconds", 1}}}}}}}}}),
        base::make<sim::ProgramDef>({.id = "ch", .root = base::JsonObject{{"block", "act.active"}, {"charges", rch(3, 2)}, {"do", base::JsonArray{base::JsonObject{{"block", "del.line"}, {"range", 14}, {"width", 1}, {"speed", 24}, {"hit", base::JsonObject{{"block", "hit.bounce"}, {"bounces", 4}, {"bounceRange", 6}, {"falloff", 0.85}}}, {"onHit", base::JsonArray{base::JsonObject{{"block", "del.chain"}, {"jumps", 4}, {"jumpRange", 6}, {"falloff", 0.85}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}}}}}}}}}}}}),
        base::make<sim::ProgramDef>({.id = "sp", .root = base::JsonObject{{"block", "act.passive"}, {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"}, {"chain", 0}, {"effects", base::JsonArray{base::JsonObject{{"block", "del.split"}, {"count", 3}, {"spread", 6}, {"share", 0.5}, {"speed", 24}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 12}}}}}}}}}}}),
      }}),
    base::make<StressKits>({.name = "summon-turret-clone-enclosure", .programs = {
        base::make<sim::ProgramDef>({.id = "pt", .root = base::JsonObject{{"block", "act.active"}, {"charges", rch(4, 2)}, {"do", base::JsonArray{base::JsonObject{{"block", "wld.pet"}, {"integrity", 250}, {"moveSpeed", 5}, {"attackRange", 4}, {"amount", 20}, {"aps", 1.2}, {"seconds", 10}, {"maxActive", 2}}}}}}),
        base::make<sim::ProgramDef>({.id = "tr", .root = base::JsonObject{{"block", "act.active"}, {"charges", rch(4, 2)}, {"do", base::JsonArray{base::JsonObject{{"block", "wld.turret"}, {"range", 6}, {"attackRange", 7}, {"integrity", 250}, {"amount", 20}, {"aps", 1.2}, {"seconds", 10}}}}}}),
        base::make<sim::ProgramDef>({.id = "cl", .root = base::JsonObject{{"block", "act.active"}, {"charges", rch(4, 2)}, {"do", base::JsonArray{base::JsonObject{{"block", "wld.clone"}, {"damageShare", 0.3}, {"damageTakenMul", 2}, {"integrity", 250}, {"seconds", 8}}}}}}),
        base::make<sim::ProgramDef>({.id = "en", .root = base::JsonObject{{"block", "act.active"}, {"charges", rch(4, 2)}, {"do", base::JsonArray{base::JsonObject{{"block", "wld.enclosure"}, {"range", 8}, {"radius", 3}, {"seconds", 4}, {"integrity", 250}}}}}}),
      }}),
    base::make<StressKits>({.name = "delay-repeat-periodic-storm", .programs = {
        base::make<sim::ProgramDef>({.id = "dr", .root = base::JsonObject{{"block", "act.active"}, {"charges", rch(3, 2)}, {"do", base::JsonArray{base::JsonObject{{"block", "del.delay"}, {"seconds", 0.5}, {"repeat", 5}, {"then", base::JsonArray{base::JsonObject{{"block", "del.nova"}, {"radius", 6}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.dot"}, {"amount", 10}, {"seconds", 3}}, base::JsonObject{{"block", "cc.slow"}, {"pct", 0.2}, {"seconds", 1.5}}}}}}}}}}}}),
        base::make<sim::ProgramDef>({.id = "pr", .root = base::JsonObject{{"block", "act.passive"}, {"trigger", base::JsonObject{{"block", "trg.periodic"}, {"seconds", 1.5}, {"effects", base::JsonArray{base::JsonObject{{"block", "del.nova"}, {"radius", 6}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 12}}}}}}}}}}}),
        base::make<sim::ProgramDef>({.id = "dt", .root = base::JsonObject{{"block", "act.passive"}, {"trigger", base::JsonObject{{"block", "trg.on_damage_taken"}, {"sources", base::JsonArray{"basicAttack", "program", "drone"}}, {"effects", base::JsonArray{base::JsonObject{{"block", "del.nova"}, {"radius", 5}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}}}}}}}}}}}),
      }}),
    base::make<StressKits>({.name = "channel-portal-trap-decoy", .programs = {
        base::make<sim::ProgramDef>({.id = "ch", .root = base::JsonObject{{"block", "act.channel"}, {"seconds", 2}, {"interval", 0.25}, {"charges", rch(4)}, {"onTick", base::JsonArray{base::JsonObject{{"block", "del.nova"}, {"radius", 6}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 12}}}}}}}}}),
        base::make<sim::ProgramDef>({.id = "tp", .root = base::JsonObject{{"block", "act.active"}, {"charges", rch(3, 3)}, {"do", base::JsonArray{base::JsonObject{{"block", "wld.trap"}, {"range", 8}, {"radius", 2}, {"arm", 0.5}, {"seconds", 30}, {"onTrigger", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 25}}}}}}}}}),
        base::make<sim::ProgramDef>({.id = "dc", .root = base::JsonObject{{"block", "act.active"}, {"charges", rch(3, 2)}, {"do", base::JsonArray{base::JsonObject{{"block", "wld.decoy"}, {"distance", 6}, {"seconds", 6}, {"integrity", 200}}}}}}),
        base::make<sim::ProgramDef>({.id = "po", .root = base::JsonObject{{"block", "act.active"}, {"charges", rch(4)}, {"do", base::JsonArray{base::JsonObject{{"block", "mob.portal"}, {"range", 8}, {"radius", 1.5}, {"seconds", 8}, {"twoWay", true}, {"bothTeams", true}}}}}}),
      }}),
    base::make<StressKits>({.name = "cheap-low-credit-spam", .programs = {
        base::make<sim::ProgramDef>({.id = "s1", .root = base::JsonObject{{"block", "act.active"}, {"charges", rch(1, 2)}, {"do", base::JsonArray{base::JsonObject{{"block", "del.nova"}, {"radius", 3}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 5}}}}}}}}}),
        base::make<sim::ProgramDef>({.id = "s2", .root = base::JsonObject{{"block", "act.passive"}, {"trigger", base::JsonObject{{"block", "trg.on_cast"}, {"every", 1}, {"effects", base::JsonArray{base::JsonObject{{"block", "del.nova"}, {"radius", 3}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 5}}}}}}}}}}}),
      }}),
    base::make<StressKits>({.name = "scaled-hybrid-8op", .programs = {
        base::make<sim::ProgramDef>({.id = "sc1", .root = base::JsonObject{{"block", "act.active"}, {"charges", rch(3, 2)}, {"do", base::JsonArray{base::JsonObject{{"block", "del.circle"}, {"range", 8}, {"radius", 3}, {"scale", base::JsonObject{{"radius", base::JsonObject{{"compute", 0.01}}}}}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.dot"}, {"amount", base::JsonObject{{"flat", 15}, {"compute", 0.2}, {"weaponPower", 0.2}}}, {"seconds", 3}, {"scale", base::JsonObject{{"seconds", base::JsonObject{{"fireRate", 0.3}}}}}}}}}}}}}),
        base::make<sim::ProgramDef>({.id = "sc2", .root = base::JsonObject{{"block", "act.active"}, {"charges", rch(4, 2)}, {"do", base::JsonArray{base::JsonObject{{"block", "wld.zone"}, {"radius", 4}, {"seconds", 4}, {"interval", 0.5}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 10}, {"maxIntegrity", 0.02}}}}}}}}}}}),
      }}),
  };

  double worstMaxTick = 0;
  double totalTickMs = 0;
  double totalTicks = 0;
  double peakEntities = 0;
  std::string worstDesc = "";
  double worstPrice = 0;
  double worstMsPerCredit = 0;
  const auto tested = base::min(buildCount, stressKits.length());

  for (double bi = 0; bi < tested; bi++) {
    const auto kit = stressKits[bi];
    const auto world = sim::createWorld(ctx, seed + bi * 101);
    const auto valid = kit->programs.filter(
        [&](base::Ref<sim::ProgramDef> p) { return sim::compileProgram(base::toJson(p), sim::BLOCKS(), ctx->rules->programs)->ok; });
    const auto price = base::max(1, sim::buildPrice(ctx, base::JsonObject{{"augments", base::JsonObject{{"compute", 4}, {"integrity", 4}}},
                                                                          {"programs", base::toJson(valid)}}));
    for (double seat = 0; seat < world->players.length(); seat++) {
      const auto p = world->players[seat];
      p->credits = 50'000'000;
      const auto base_ =
          *ctx->map->bases.find([&](base::Ref<sim::MapBase> b) { return b->team == (p->team == 0 ? sim::TeamName::A : sim::TeamName::B); });
      placeOp(world, seat, base_->x, base_->y);
      sim::commitBuild(ctx, world, seat,
                       base::JsonObject{{"augments", base::JsonObject{{"compute", 4}, {"integrity", 4}}}, {"programs", base::toJson(valid)}});
      refillCharges(world, seat);
      const auto op = *world->entities.find([&](base::Ref<sim::Entity> u) { return u->id == p->entityId; });
      op->maxHp = 100'000;
      op->hp = 100'000;
      // Cluster all 8 Operatives in mid lane to maximize collision, AoE, trigger, and vision work.
      const auto angle = (seat / 8) * base::inexact::PI * 2;
      placeOp(world, seat, 50 + base::inexact::cos(angle) * 3, 50 + base::inexact::sin(angle) * 3);
    }

    // Warm up 10 ticks, then measure 150 ticks (5 seconds of simultaneous 8-Op spam).
    for (double k = 0; k < 10; k++) sim::step(ctx, world);
    double kitMax = 0;
    double kitSum = 0;
    const auto ticks = 5 * hz;
    for (double tick = 0; tick < ticks; tick++) {
      if (base::mod(tick, ctx->mode->windowTicks) == 0) {
        for (double seat = 0; seat < world->players.length(); seat++) {
          const auto p = world->players[seat];
          const auto foeSeat = seat < 4 ? 4 + (base::mod(seat, 4)) : base::mod(seat, 4);
          const auto foeOp = *world->entities.find([&](base::Ref<sim::Entity> u) { return u->id == world->players[foeSeat]->entityId; });
          const auto foeAlias = foeOp->alias[p->team] > 0 ? foeOp->alias[p->team] : foeOp->id;
          for (const auto& ps : p->programs) {
            if (ps->prog->kind == sim::ProgramKind::passive || ps->prog->innate.orElse(false) || ps->charges < 1) continue;
            const auto aim = ps->prog->aims[0];
            const base::JsonObject cmd{{"type", "cast"}, {"program", ps->prog->id}};
            if (aim->kind == sim::AimKind::enemy) {
              cmd.set("target", foeAlias);
            } else if (aim->kind == sim::AimKind::point) {
              cmd.set("x", foeOp->x);
              cmd.set("y", foeOp->y);
            }
            sim::submitCommand(ctx, world, seat, cmd);
            break;
          }
        }
      }
      const auto t0 = nowMs();
      sim::step(ctx, world);
      const auto dt = nowMs() - t0;
      kitSum += dt;
      if (dt > kitMax) kitMax = dt;
      if (world->entities.length() > peakEntities) peakEntities = world->entities.length();
    }
    totalTickMs += kitSum;
    totalTicks += ticks;
    const auto msPerCredit = (kitSum / ticks) / price;
    if (kitMax > worstMaxTick || msPerCredit > worstMsPerCredit) {
      if (kitMax > worstMaxTick) worstMaxTick = kitMax;
      if (msPerCredit > worstMsPerCredit) {
        worstMsPerCredit = msPerCredit;
        worstDesc = kit->name;
        worstPrice = price;
      }
    }
  }

  return base::make<TickCostProbeResult>({
      .buildsTested = tested,
      .maxTickMs = worstMaxTick,
      .meanTickMs = totalTicks > 0 ? totalTickMs / totalTicks : 0,
      .peakEntities = peakEntities,
      .worstBuildDesc = worstDesc,
      .worstBuildPrice = worstPrice,
      .worstMsPerCredit = worstMsPerCredit,
      .ceilingTickMs = ceilingTickMs,
      .breached = worstMaxTick >= ceilingTickMs,
  });
}

}  // namespace cl::league
