// The shop. A transaction replaces the whole build (Augments and Programs together): it is checked as a unit
// and booked as a unit, and it costs max(0, P(E_new) - P(E_old)) (v2 sections 6 and 7). P is the price function
// in pricing/price.ts.
//
// E is the equipped build plus every Program and cast-time Augment level that still funds an unresolved effect
// (reservations):
// - Every effect that outlives its cast reserves its Program and snapshotted Augments until all descendants have
//   resolved: queued/delayed events, projectiles and homing shots in flight, finite zones/traps/telegraphs/walls/
//   barriers/portals/smokes/brushes/time-stop domes, remote wards, summons, and finite statuses (including finite
//   effects spawned by a standing zone, and Programs within `credits.usedProgramLockSeconds`).
// - Always-on standing statuses (until >= FOREVER), standing zones (until >= FOREVER), and orbiting Sensors end
//   immediately on sell and do not reserve once stopped.
// - A Program that is still equipped unchanged is not counted twice.
// - Releasing a reservation pays nothing; the smaller E is simply the new baseline.
// - Purchases only inside the own base or while dead.
// - A rebuild does not wash away spent charges (programs/runtime.ts, equipPrograms).
// - Changing a maximum does not refill: current Integrity, Bandwidth and Energy keep their absolute value and
//   are clamped to a lower maximum (v2 section 6). This replaces the M1 decision 21.
#include "sim/systems/transaction.h"
#include "sim/content/rules.h"
#include "sim/content/statLimits.h"
#include "sim/context.h"
#include "sim/pricing/price.h"
#include "sim/pricing/stats.h"
#include "sim/programs/blocks/interference.h"
#include "sim/programs/casting.h"
#include "sim/programs/derive.h"
#include "sim/programs/registry.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/programs/validate.h"
#include "sim/systems/events.h"
#include "sim/systems/movement.h"
#include "sim/systems/respawn.h"
#include "sim/systems/sellLock.h"
#include "sim/types.h"
#include "sim/world/entity.h"

namespace cl::sim {

namespace {
struct Checked;
}

static base::Array<base::Ref<ProgramDef>> purchasedPrograms(base::Ref<Player> player);
static base::WeakMap<base::Ref<Rules>, base::Array<base::Ref<CompiledProgram>>> innateByRules();
static bool reservesStatus(std::string kind);
static void collectActiveReservations(base::Ref<World> world, double seat, base::Fn<void(base::Ref<CompiledProgram>, base::Record<double>)> visit);
static base::Array<base::Ref<CompiledProgram>> equippedPrograms(base::Ref<Player> player);
static base::Array<base::Ref<CompiledProgram>> pricedReservations(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat,
                                                                  base::Record<double> augments, base::Array<base::Ref<CompiledProgram>> equipped);
static base::Ref<Checked> check(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat, base::Json build);

/** Returns a complete, canonical, compiled copy of the build, or the reasons why it is not a legal build. */
base::Union<NormalisedBuild, BuildProblem> normaliseBuild(base::Ref<Rules> rules, base::Json build) {
  const auto bad = [&](std::string reason, base::Array<std::string> errors = {}) {
    return base::make<BuildProblem>({.reason = reason, .errors = errors});
  };
  if (!build.isObject()) return bad("malformedBuild");
  for (const auto& k : build.asObject().keys()) {
    if (k != "augments" && k != "programs") return bad("malformedBuild", {base::cat("unexpected field \"", k, "\" in build")});
  }
  const auto raw = build["augments"];
  if (!raw.isObject()) return bad("malformedBuild");
  const auto levels = raw.asObject();
  for (const auto& key : levels.keys()) {
    if (!rules->augments.has(key)) return bad("unknownAugment", {base::cat("unknown Augment \"", key, "\"")});
  }
  const base::Record<double> augments;
  for (const auto& id : rules->augmentIds) {
    const auto level = levels.has(id) ? levels[id] : base::Json(0);
    if (!level.isNumber() || !base::isInteger(level.asNumber()) || level.asNumber() < 0)
      return bad("invalidLevel", {base::cat("Augment \"", id, "\": the level must be a whole number of 0 or more")});
    if (level.asNumber() > MAX_AUGMENT_LEVEL)
      return bad("aboveMaxLevel", {base::cat("Augment \"", id, "\": the highest level is ", MAX_AUGMENT_LEVEL)});
    augments.set(id, level.asNumber());
  }
  const auto list = build["programs"];
  const auto innate = innatePrograms(rules);
  base::Array<base::Ref<CompiledProgram>> programs;
  if (!list.isUndefined()) {
    if (!list.isArray()) return bad("malformedBuild", {"programs must be a list"});
    if (list.asArray().length() > rules->programs->maxProgramsPerBuild + innate.length()) {
      return bad("invalidProgram", {base::cat("a build may hold at most ", rules->programs->maxProgramsPerBuild,
                                              " Programs on this server; this one has ", list.asArray().length())});
    }
    const base::Array<std::string> errors;
    for (const auto& def : list.asArray()) {
      const auto r = compileProgram(def, BLOCKS(), rules->programs);
      if (r->program)
        programs.push(*r->program);
      else
        for (const auto& e : r->errors) errors.push(e);
    }
    if (innate.length() > 0) {
      // What every Operative holds is not bought: a build may list it (a view's build does) and that entry is
      // dropped here; anything else under its id is refused, because the id belongs to the innate Program.
      const base::Array<base::Ref<CompiledProgram>> purchased;
      for (const auto& p : programs) {
        const auto own = innate.find([&](base::Ref<CompiledProgram> q) { return q->id == p->id; });
        if (!own)
          purchased.push(p);
        else if (own->key != p->key)
          errors.push(base::cat("Program \"", p->id, "\": this id is reserved for the ", own->name,
                                " every Operative has; a Program of your own needs another id"));
      }
      programs = purchased;
    }
    if (errors.length() == 0)
      for (const auto& e : checkBuild(programs, rules->programs)) errors.push(e);
    if (errors.length() > 0) return bad("invalidProgram", errors);
  }
  // The innate Programs are equipped with every build, whatever the request says: they cannot be sold. They
  // stand after the purchased ones, so that a purchased Program keeps the place it would have without them.
  return base::make<NormalisedBuild>({.augments = augments, .programs = innate.length() > 0 ? programs.concat(innate) : programs});
}

/** Definitions of the Programs a player has bought: what it holds, without the innate ones. */
static base::Array<base::Ref<ProgramDef>> purchasedPrograms(base::Ref<Player> player) {
  const base::Array<base::Ref<ProgramDef>> out;
  for (const auto& ps : player->programs)
    if (!ps->prog->innate.orElse(false)) out.push(ps->prog->def);
  return out;
}

static base::WeakMap<base::Ref<Rules>, base::Array<base::Ref<CompiledProgram>>> innateByRules() {
  static thread_local const base::WeakMap<base::Ref<Rules>, base::Array<base::Ref<CompiledProgram>>> value;
  return value;
}

/**
 * The Programs every Operative holds without buying them (content/balance.json, `innateUplink`), compiled once
 * per set of rules and marked `innate`: the price function leaves them out, and `normaliseBuild` puts them
 * into every build. Empty when the switch is off.
 */
base::Array<base::Ref<CompiledProgram>> innatePrograms(base::Ref<Rules> rules) {
  auto list = innateByRules().get(rules);
  if (!list) {
    list = base::Array<base::Ref<CompiledProgram>>{};
    for (const auto& def : rules->innate) {
      const auto r = compileProgram(def, BLOCKS(), rules->programs);
      if (!r->program) throw base::Error(base::cat("balance: the innate Program is not a legal Program: ", r->errors.join("; ")));
      const auto copy = base::make<CompiledProgram>(**r->program);
      copy->innate = true;
      list->push(copy);
    }
    innateByRules().set(rules, *list);
  }
  return *list;
}

/** Purchases only inside the own base or while dead (spec v3 section 6). */
bool canShop(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Player> player) {
  const auto e = *getEntity(world, player->entityId);
  return !e->alive || inOwnBase(ctx, e);
}

static bool reservesStatus(std::string kind) {
  // Game-rule markers and bare stack counters do not reserve; every live effect status reserves until resolved.
  return kind != "fatigue" && kind != "portal_cd" && kind != "stack";
}

/** Collects every unresolved execution of `seat` (including borrowed-copy descendants via `copySource`) that reserves its Program and Augments. */
static void collectActiveReservations(base::Ref<World> world, double seat, base::Fn<void(base::Ref<CompiledProgram>, base::Record<double>)> visit) {
  const auto fromExec = [&](base::Ref<Exec> x) {
    if (x->seat != seat) return;
    const base::Opt<base::Ref<CompiledProgram>> prog =
        x->copySource ? x->copySource : (x->granted.orElse(false) ? base::Opt<base::Ref<CompiledProgram>>(base::none) : x->prog);
    if (!prog || prog->innate.orElse(false)) return;
    visit(*prog, x->augments);
  };
  for (double i = 0; i < world->fxQueue.length(); i++)
    if (!world->fxQueue[i]->exec->standing) fromExec(world->fxQueue[i]->exec);
  for (double i = 0; i < world->fxDelayed.length(); i++) fromExec(world->fxDelayed[i]->exec);
  for (double i = 0; i < world->statuses.length(); i++) {
    const auto s = world->statuses[i];
    if (s->until < FOREVER && s->until > world->tick && reservesStatus(base::str(s->kind))) fromExec(s->exec);
  }
  for (double i = 0; i < world->entities.length(); i++) {
    const auto e = world->entities[i];
    if (e->removed || !e->alive || !e->obj) continue;
    const auto o = *e->obj;
    if (o.is<ShotObject>() || o.is<HomingObject>() || o.is<SummonObject>() || o.is<WardObject>()) {
      fromExec(CL_GET(o, exec));
    } else if (const auto oZone = o.tryAs<ZoneObject>(); oZone && oZone->until < FOREVER) {
      fromExec(oZone->exec);
    }
  }
  const auto player = world->players.get(seat);
  if (player && player->copy && player->copy->until > world->tick && !player->copy->source->innate.orElse(false)) {
    visit(player->copy->source, player->build->augments);
  }
}

/**
 * Programs of a player that are not part of `equipped` but still fund unresolved effects,
 * each once, in deterministic order.
 */
base::Array<base::Ref<CompiledProgram>> retainedPrograms(base::Ref<World> world, double seat, base::Array<base::Ref<CompiledProgram>> equipped) {
  const base::Array<base::Ref<CompiledProgram>> out;
  collectActiveReservations(world, seat, [&](base::Ref<CompiledProgram> prog, base::Record<double>) {
    for (const auto& p : equipped)
      if (p->key == prog->key) return;
    for (const auto& p : out)
      if (p->key == prog->key) return;
    out.push(prog);
  });
  return out;
}

/**
 * Effective Augment levels of a player including snapshotted Augment levels reserved by unresolved executions
 * AND active post-use Program locks (`usedLocks[i].augments`), taken coordinate-wise maximum so selling
 * stats while cast descendants live or a scaling Program is locked cannot extract synergy refunds.
 */
base::Record<double> reservedAugments(base::Ref<World> world, double seat, base::Record<double> base_) {
  const auto out = base_.clone();
  const auto bump = [&](base::Record<double> aug) {
    for (const auto& id : aug.keys()) {
      const double lv = aug.get(id).orElse(0);
      if (lv > out.get(id).orElse(0)) out.set(id, lv);
    }
  };
  collectActiveReservations(world, seat, [&](base::Ref<CompiledProgram> /*prog*/, base::Record<double> aug) { bump(aug); });
  const auto player = world->players.get(seat);
  if (player) {
    for (double i = 0; i < player->usedLocks.length(); i++) {
      const auto lock = player->usedLocks[i];
      if (lock->until > world->tick && !lock->prog->innate.orElse(false)) bump(lock->augments);
    }
  }
  return out;
}

static base::Array<base::Ref<CompiledProgram>> equippedPrograms(base::Ref<Player> player) {
  return player->programs.map([&](base::Ref<ProgramState> ps) { return ps->prog; });
}

/** A live definition is already funded by an equipped, locked upgrade of the same Program. */
static base::Array<base::Ref<CompiledProgram>> pricedReservations(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat,
                                                                  base::Record<double> augments, base::Array<base::Ref<CompiledProgram>> equipped) {
  const auto retained = retainedPrograms(world, seat, equipped);
  if (ctx->rules->credits->usedProgramLockTicks == 0) return retained;
  return retained.filter([&](base::Ref<CompiledProgram> old) {
    return !equipped.some([&](base::Ref<CompiledProgram> next) { return next->id == old->id && isLockedProgramUpgrade(ctx, augments, old, next); });
  });
}

/** P(E) of what the player holds right now, reservations included, with its breakdown. */
base::Ref<PriceBreakdown> currentPrice(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat) {
  const auto player = world->players[seat];
  const auto equipped = equippedPrograms(player);
  const auto aug = reservedAugments(world, seat, player->build->augments);
  return priceBuild(ctx->pricing, aug, equipped, pricedReservations(ctx, world, seat, aug, equipped));
}

/** P(E) of a build on its own, without any reservations: what a preview or a bot's plan works with. */
double buildPrice(base::Ref<MatchContext> ctx, base::Json build) {
  const auto next = normaliseBuild(ctx->rules, build);
  if (next.is<BuildProblem>()) return 0;
  const auto nextNormalisedBuild = next.as<NormalisedBuild>();
  return priceBuild(ctx->pricing, nextNormalisedBuild->augments, nextNormalisedBuild->programs)->total;
}

/** The breakdown of a build on its own, or the reasons why it is not a legal build. */
base::Union<PriceBreakdown, BuildProblem> explainBuild(base::Ref<MatchContext> ctx, base::Json build) {
  const auto next = normaliseBuild(ctx->rules, build);
  if (const auto nextBuildProblem = next.tryAs<BuildProblem>()) return *nextBuildProblem;
  const auto nextNormalisedBuild = next.as<NormalisedBuild>();
  return priceBuild(ctx->pricing, nextNormalisedBuild->augments, nextNormalisedBuild->programs);
}

namespace {
struct Checked {
  base::Ref<Quote> quote;
  base::Null<base::Ref<NormalisedBuild>> next;
};
CL_FIELDS(Checked, quote, next);
}  // namespace

static base::Ref<Checked> check(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat, base::Json build) {
  const auto player = world->players.get(seat);
  if (!player)
    return base::make<Checked>(
        {.quote = base::make<Quote>({.ok = false, .cost = 0, .refund = 0, .reason = "unknownSeat", .price = 0, .revision = 0, .errors = {}}),
         .next = base::none});
  const auto next = normaliseBuild(ctx->rules, build);
  if (const auto nextBuildProblem = next.tryAs<BuildProblem>()) {
    return base::make<Checked>({.quote = base::make<Quote>({.ok = false,
                                                            .cost = 0,
                                                            .refund = 0,
                                                            .reason = nextBuildProblem->reason,
                                                            .price = 0,
                                                            .revision = player->revision,
                                                            .errors = nextBuildProblem->errors}),
                                .next = base::none});
  }
  const auto nextNormalisedBuild = next.as<NormalisedBuild>();
  const auto before = currentPrice(ctx, world, seat)->total;
  const auto canTrade = canShop(ctx, world, *player);
  const auto afterAug = reservedAugments(world, seat, nextNormalisedBuild->augments);
  if (canTrade && ctx->rules->credits->usedProgramLockTicks > 0) {
    const auto locks = programSellLockUntil(world, seat);
    std::string lockedName = "";
    double lockedUntil = 0;
    std::string lockedReason = "";
    for (const auto& ps : player->programs) {
      if (ps->prog->innate.orElse(false)) continue;
      const auto until = locks.get(ps->prog->id).orElse(0);
      if (until <= world->tick) continue;
      const auto replacement = nextNormalisedBuild->programs.find([&](base::Ref<CompiledProgram> prog) { return prog->id == ps->prog->id; });
      const auto violated = !replacement || (replacement->key != ps->prog->key && !isLockedProgramUpgrade(ctx, afterAug, ps->prog, *replacement));
      if (violated && until > lockedUntil) {
        lockedUntil = until;
        lockedName = ps->prog->name;
        lockedReason = base::cat(lockedName, " cannot be sold, downgraded, or reshaped");
      }
    }
    const auto augFloors = lockedAugmentFloors(world, seat);
    for (const auto& [augId, info] : augFloors) {
      const auto nextLv = nextNormalisedBuild->augments.get(augId).orElse(0);
      if (nextLv < info->minLevel && info->until > lockedUntil) {
        lockedUntil = info->until;
        lockedName = info->programName;
        lockedReason = base::cat(augId, " cannot be lowered while ", info->programName, " is locked");
      }
    }
    if (lockedUntil > world->tick) {
      const auto seconds = base::ceil((lockedUntil - world->tick) / ctx->rules->tickRate);
      const base::Array<std::string> errors = {base::cat(lockedReason, " for another ", seconds, "s.")};
      return base::make<Checked>(
          {.quote = base::make<Quote>(
               {.ok = false, .cost = 0, .refund = 0, .reason = "programSellLocked", .price = before, .revision = player->revision, .errors = errors}),
           .next = base::none});
    }
  }
  const auto after =
      priceBuild(ctx->pricing, afterAug, nextNormalisedBuild->programs, pricedReservations(ctx, world, seat, afterAug, nextNormalisedBuild->programs))
          ->total;
  const auto cost = base::max(0, after - before);
  const auto refund = before > after ? base::floor(ctx->rules->credits->sellRefund * (before - after)) : 0;
  const auto quote = base::make<Quote>(
      {.ok = true, .cost = cost, .refund = refund, .reason = base::none, .price = after, .revision = player->revision, .errors = {}});
  if (!canTrade) {
    quote->ok = false;
    quote->reason = "notInBase";
  } else if (cost > player->credits) {
    quote->ok = false;
    quote->reason = "insufficientCredits";
  }
  return base::make<Checked>({.quote = quote, .next = nextNormalisedBuild});
}

/** Checks a transaction against the current state without changing anything. */
base::Ref<Quote> quoteBuild(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat, base::Json build) {
  return check(ctx, world, seat, build)->quote;
}

/**
 * Validates the transaction again and books it atomically: either Credits and build both change, or nothing does.
 * A build that is worth less than the current one pays back `sellRefund * (P(old) - P(new))`.
 *
 * With `expect` the commit is bound to a quote: it is refused if the player's build has changed since
 * (`staleQuote`) or if the price is no longer the one quoted (`priceChanged`, for example because a
 * reservation ended or began). It is never silently charged at a different price (v2 section 48).
 */
base::Ref<Quote> commitBuild(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat, base::Json build,
                             base::Opt<base::Ref<QuoteRef>> expect) {
  const auto checkResult = check(ctx, world, seat, build);
  const auto quote = checkResult->quote;
  const auto next = checkResult->next;
  if (!next || quote->reason == "notInBase") return quote;
  if (expect) {
    if (expect->revision != quote->revision) {
      const auto copy = base::make<Quote>(*quote);
      copy->ok = false;
      copy->reason = "staleQuote";
      return copy;
    }
    const auto expectRefund = expect->refund.orElse(0);
    if (expect->cost != quote->cost || expectRefund != quote->refund) {
      const auto copy = base::make<Quote>(*quote);
      copy->ok = false;
      copy->reason = "priceChanged";
      return copy;
    }
  }
  if (!quote->ok) return quote;
  const auto player = world->players[seat];
  player->credits = player->credits - quote->cost + quote->refund;
  player->spent = base::max(0, player->spent + quote->cost - quote->refund);
  player->build = base::make<Build>({.augments = next->augments, .programs = {}});
  player->revision++;
  const auto e = *getEntity(world, player->entityId);
  equipPrograms(base::make<Rt>({.ctx = ctx, .world = world}), player, next->programs);
  // Keep any active post-use lock attached to the upgraded Program definition.
  for (double i = 0; i < player->usedLocks.length(); i++) {
    const auto lock = player->usedLocks[i];
    const auto upgraded = player->programs.find([&](base::Ref<ProgramState> ps) { return ps->prog->id == lock->prog->id; });
    if (upgraded) lock->prog = upgraded->prog;
  }
  // The Programs in use are the ones the runtime kept (an unchanged Program keeps its earlier compilation).
  // The build is what was bought: an innate Program is held and can be cast, and is not part of the build.
  player->build->programs = purchasedPrograms(player);
  // Reprice any held borrowed copy against the updated full build; drop it if no longer legal.
  if (player->copy) repriceCopy(ctx, player);
  player->price = priceBuild(ctx->pricing, next->augments, next->programs)->total;
  applyBuild(ctx, world, e, player->build);
  world->events.push(base::make<SimEventPurchase>({.tick = world->tick, .seat = seat, .cost = quote->cost, .refund = quote->refund}));
  emitPrivate(world, seat,
              base::make<ViewEventPurchase>({.tick = world->tick,
                                             .cost = quote->cost,
                                             .refund = quote->refund,
                                             .credits = player->credits,
                                             .price = quote->price,
                                             .revision = player->revision}));
  const auto copy = base::make<Quote>(*quote);
  copy->revision = player->revision;
  return copy;
}

/**
 * Derives an Operative's base stats from the regulation Operative and its Augments, then its current stats
 * from those and its statuses. Current pools keep their absolute value and are clamped to a lower maximum.
 */
void applyBuild(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, base::Ref<Build> build) {
  const auto rules = ctx->rules;
  const auto base_ = rules->operative;
  double maxHp = base_->maxHp;
  double regenPerTick = base_->regen;
  double damage = base_->attack->damage;
  double attackRange = base_->attack->range;
  double projSpeedPerSecond = base_->attack->projSpeed * rules->tickRate;
  double plating = base_->plating;
  double firewall = base_->firewall;
  double radius = base_->radius;
  double resilience = 0;
  double critChance = 0;
  double lifesteal = 0;
  double kineticPen = 0;
  double techPen = 0;
  double healPower = 0;
  double rechargeHaste = 0;
  double attacksPerSecond = rules->operativeAttacksPerSecond;
  double speedPerSecond = rules->operativeSpeedPerSecond;
  double visionRange = base_->vision;
  double compute = rules->operativeCompute;
  double bwMax = rules->bandwidth->max;
  double bwRegen = rules->bandwidth->regen;
  double enMax = rules->energy->max;
  double enRegen = rules->energy->regen;
  for (const auto& id : rules->augmentIds) {
    const auto a = rules->augments[id];
    const auto level = build->augments.get(id).orElse(0);
    const auto bonus = augmentBonus(rules, a, level);
    const auto regen = (level * a->regenPerLevel.orElse(0)) / rules->tickRate;
    if (a->stat == AugmentStat::integrity)
      maxHp += bonus;
    else if (a->stat == AugmentStat::regen)
      regenPerTick += bonus / rules->tickRate;
    else if (a->stat == AugmentStat::attackDamage)
      damage += bonus;
    else if (a->stat == AugmentStat::attackRange)
      attackRange += bonus;
    else if (a->stat == AugmentStat::projectileSpeed)
      projSpeedPerSecond += bonus;
    else if (a->stat == AugmentStat::critChance)
      critChance += bonus;
    else if (a->stat == AugmentStat::lifesteal)
      lifesteal += bonus;
    else if (a->stat == AugmentStat::kineticPen)
      kineticPen += bonus;
    else if (a->stat == AugmentStat::techPen)
      techPen += bonus;
    else if (a->stat == AugmentStat::healPower)
      healPower += bonus;
    else if (a->stat == AugmentStat::rechargeHaste)
      rechargeHaste += bonus;
    else if (a->stat == AugmentStat::plating)
      plating += bonus;
    else if (a->stat == AugmentStat::firewall)
      firewall += bonus;
    else if (a->stat == AugmentStat::radius) {
      radius += bonus;
      maxHp += fullSteps(a, level, bonus) * a->integrityPerLevel.orElse(0);
    } else if (a->stat == AugmentStat::resilience)
      resilience += bonus;
    else if (a->stat == AugmentStat::attacksPerSecond)
      attacksPerSecond += bonus;
    else if (a->stat == AugmentStat::moveSpeed)
      speedPerSecond += bonus;
    else if (a->stat == AugmentStat::visionRange)
      visionRange += bonus;
    else if (a->stat == AugmentStat::compute)
      compute += bonus;
    else if (a->stat == AugmentStat::bandwidth) {
      bwMax += bonus;
      bwRegen += regen;
    } else if (a->stat == AugmentStat::bandwidthRegen)
      bwRegen += bonus / rules->tickRate;
    else if (a->stat == AugmentStat::energy) {
      enMax += bonus;
      enRegen += regen;
    } else if (a->stat == AugmentStat::energyRegen)
      enRegen += bonus / rules->tickRate;
  }
  const auto prevRadius = e->radius;
  e->maxHp = maxHp;
  if (e->hp > maxHp) e->hp = maxHp;
  e->bwMax = bwMax;
  if (e->bw > bwMax) e->bw = bwMax;
  e->bwRegen = bwRegen;
  e->enMax = enMax;
  if (e->en > enMax) e->en = enMax;
  e->enRegen = enRegen;
  e->radius = radius;
  e->resilience = base::min(80, base::max(0, resilience));
  e->critChance = base::min(1, base::max(0, critChance / 100));
  if (e->critChance == 0) e->critAcc = 0;
  e->baseLifesteal = base::min(0.8, base::max(0, lifesteal / 100));
  e->kineticPen = base::min(0.6, base::max(0, kineticPen / 100));
  e->techPen = base::min(0.6, base::max(0, techPen / 100));
  e->healPower = base::min(2, base::max(0, healPower / 100));
  e->baseRechargeHaste = base::min(2, base::max(0, rechargeHaste / 100));
  e->atkRange = attackRange;
  e->projSpeed = projSpeedPerSecond / rules->tickRate;
  e->vision = visionRange;
  e->baseRegen = regenPerTick;
  e->baseAtkDamage = damage;
  e->basePlating = plating;
  e->baseFirewall = firewall;
  e->baseAps = attacksPerSecond;
  e->baseSpeed = speedPerSecond / rules->tickRate;
  e->baseCompute = compute;
  deriveStats(base::make<Rt>({.ctx = ctx, .world = world}), e);
  if (e->alive && radius > prevRadius) resolveWalls(ctx->grid, e);
}

}  // namespace cl::sim
