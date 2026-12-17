// Fixtures for Program tests: equipping builds, casting, and reading what happened.
#include "tests/sim/programs.h"
#include "base/test.h"
#include "sim/context.h"
#include "sim/pricing/price.h"
#include "sim/programs/lineage.h"
#include "sim/programs/registry.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "sim/programs/validate.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"

namespace cl::sim {

base::Json QUICK() {
  static thread_local const base::Json value =
      base::JsonObject{{"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}};
  return value;
}

/** An active Program with the given children, on a quick recharge. */
base::Ref<ProgramDef> active(std::string id, base::Array<base::Json> children, base::Record<base::Json> extra) {
  const base::JsonObject root{{"block", "act.active"}, {"charges", QUICK()}, {"do", children}};
  root.assign(extra);
  return base::make<ProgramDef>({.id = id, .root = root});
}

/** A targeted Program with the given effects. */
base::Ref<ProgramDef> targeted(std::string id, base::Array<base::Json> effects, double range, base::Record<base::Json> extra) {
  return active(id, base::Array<base::Json>{base::JsonObject{{"block", "del.target_enemy"}, {"range", range}, {"effects", effects}}}, extra);
}

base::Json HIT_50() {
  static thread_local const base::Json value = base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}, {"type", "override"}};
  return value;
}

/** Compiles a definition and fails the test with the reasons if it is not valid. */
base::Ref<CompiledProgram> compiled(base::Json def) {
  const auto s = scene();
  const auto r = compileProgram(def, BLOCKS(), s->ctx->rules->programs);
  test::ok(r->program, "expected a valid Program, got: " + r->errors.join(" | "));
  return *r->program;
}

/** The reasons for which a definition is rejected (empty if it is valid). */
base::Array<std::string> errorsOf(base::Json def) {
  const auto s = scene();
  return compileProgram(def, BLOCKS(), s->ctx->rules->programs)->errors;
}

/**
 * Buys a build for a seat with plenty of Credits and, unless told otherwise, fills every charge: a newly bought
 * Program starts empty, which most tests do not want to wait for.
 */
void equip(base::Ref<Scene> s, double seat, base::Array<base::Ref<ProgramDef>> programs, base::Record<double> augments, bool fill, double credits) {
  const auto p = s->world->players[seat];
  p->credits = credits;
  const auto e = operative(s, seat);
  // Purchases are legal only in the base: the Operative is put there for the moment of the transaction.
  const double x = e->x;
  const double y = e->y;
  const auto spawn = s->ctx->bases[p->team]->spawns[p->slot];
  e->x = spawn->x;
  e->y = spawn->y;
  const auto q = commitBuild(s->ctx, s->world, seat, base::toJson(base::make<Build>({.augments = augments, .programs = programs})));
  e->x = x;
  e->y = y;
  test::ok(q->ok, base::cat("build refused (", q->reason.orElse("null"), "): ", q->errors.join(" | ")));
  e->hp = e->maxHp;
  e->bw = e->bwMax;
  e->en = e->enMax;
  if (fill) recharge(s, seat);
}

void recharge(base::Ref<Scene> s, double seat) {
  for (const auto& ps : s->world->players[seat]->programs) {
    ps->charges = ps->prog->maxCharges;
    ps->fill = 0;
  }
}

base::Ref<ProgramState> programState(base::Ref<Scene> s, double seat, std::string id) {
  const auto ps = s->world->players[seat]->programs.find([&](base::Ref<ProgramState> p) { return p->prog->id == id; });
  test::ok(ps, base::cat("seat ", seat, " has no Program ", id));
  return *ps;
}

/**
 * Sends a cast command, runs until it has been applied, and then `after` more ticks. The tick in which the
 * command is applied is simulated in full, so an instant effect has landed when this returns.
 */
base::Ref<CastResult> cast(base::Ref<Scene> s, double seat, std::string program, base::Ref<CastOptions> o, double after) {
  const auto cmd = base::make<CommandCast>({.type = CommandTag::cast, .program = program});
  if (o->target) cmd->target = aliasFor(s, seat, *o->target);
  if (o->x.has()) {
    cmd->x = o->x;
    cmd->y = o->y;
  }
  test::ok(send(s, seat, cmd), "cast command accepted into the buffer");
  base::Array<SimEvent> log;
  for (double i = 0; i < 4 * s->ctx->windowTicks && s->world->commandBuffer.length() > 0; i++) log = log.concat(runLog(s, 1));
  test::equal(s->world->commandBuffer.length(), 0, "the command was applied");
  const auto rejected = s->world->seatEvents[seat].filter([&](ViewEvent e) {
    const auto eRejected = e.tryAs<ViewEventRejected>();
    return eRejected && eRejected->command == "cast";
  });
  const base::Null<std::string> reason =
      rejected.length() > 0 ? base::Null<std::string>(rejected[rejected.length() - 1].as<ViewEventRejected>()->reason) : base::none;
  if (after > 0) log = log.concat(runLog(s, after));
  return base::make<CastResult>({.reason = reason, .log = log});
}

/** Runs ticks and returns every authoritative event of that time (the per-window list is cleared as it goes). */
base::Array<SimEvent> runLog(base::Ref<Scene> s, double ticks) {
  const base::Array<SimEvent> log;
  double seen = s->world->events.length();
  for (double i = 0; i < ticks; i++) {
    if (base::mod(s->world->tick, s->ctx->windowTicks) == 0) seen = 0;
    step(s->ctx, s->world);
    for (double k = seen; k < s->world->events.length(); k++) log.push(s->world->events[k]);
    seen = s->world->events.length();
  }
  return log;
}

base::Array<base::Ref<DamageToResult>> damageTo(base::Array<SimEvent> log, base::Ref<Entity> target) {
  const base::Array<base::Ref<DamageToResult>> out;
  for (const auto& ev : log) {
    if (const auto evDamage = ev.tryAs<SimEventDamage>(); evDamage && evDamage->targetId == target->id) {
      out.push(base::make<DamageToResult>({.amount = evDamage->amount, .instance = evDamage->instance}));
    }
  }
  return out;
}

double totalDamage(base::Array<SimEvent> log, base::Ref<Entity> target) {
  double sum = 0;
  for (const auto& d : damageTo(log, target)) sum += d->amount;
  return sum;
}

/** Block chains of all damage a unit took, for lineage assertions. */
base::Array<std::string> chains(base::Array<SimEvent> log, base::Ref<Entity> target) {
  return damageTo(log, target).map([&](base::Ref<DamageToResult> d) {
    const auto lineage = lineageOf(d->instance);
    return lineage ? lineage->chain.join(" > ") : "none";
  });
}

// ---- prices -----------------------------------------------------------------------------------------------------

/** The shipped pricing data with some coefficients replaced. Unknown names are refused, to catch typos. */
base::Ref<PricingData> withCoefficients(base::Record<double> values) {
  const auto coefficients = DEFAULT_PRICING()->coefficients.clone();
  for (const auto& name : values.keys()) {
    const auto old = coefficients.get(name);
    if (!old) throw base::Error(base::cat("pricing data has no coefficient \"", name, "\""));
    const auto copy = base::make<PricingCoefficient>(**old);
    copy->value = values[name];
    coefficients.set(name, copy);
  }
  const auto copy = base::make<PricingData>(*DEFAULT_PRICING());
  copy->coefficients = coefficients;
  return copy;
}

/** P(E) of a build with the shipped pricing data in the scripted mode (3-tick windows). */
base::Ref<PriceBreakdown> price(base::Array<base::Json> programs, base::Record<double> augments, base::Ref<PriceOptions> o) {
  const auto s = o->balance ? scene(base::make<SceneOptions>({.balance = o->balance})) : scene();
  const auto pricing = o->coefficients ? withCoefficients(*o->coefficients) : DEFAULT_PRICING();
  const auto pc = createPriceContext(s->ctx->rules, pricing, 3, o->teamSize.orElse(1));
  const auto list = programs.map([&](base::Json p) { return compiled(p); });
  const base::Record<double> levels;
  for (const auto& id : s->ctx->rules->augmentIds) levels.set(id, augments.get(id).orElse(0));
  return priceBuild(pc, levels, list);
}

double total(base::Array<base::Json> programs, base::Record<double> augments, base::Ref<PriceOptions> o) {
  return price(programs, augments, o)->total;
}

/** Credits of every line of a breakdown whose term is `term`. */
double termCredits(base::Ref<PriceBreakdown> b, std::string term) {
  double sum = 0;
  for (const auto& p : b->programs)
    for (const auto& l : p->lines)
      if (l->term == term) sum += l->credits;
  return sum;
}

/**
 * P(E) without the burst term and before rounding: the stat terms plus every line of every Program except the
 * burst lines. The burst term is convex in the build's damage, so statements of the kind "twice the damage, twice
 * the price" hold for this figure only.
 */
double withoutBurst(base::Array<base::Json> programs, base::Record<double> augments, base::Ref<PriceOptions> o) {
  const auto b = price(programs, augments, o);
  double sum = b->augments;
  for (const auto& p : b->programs)
    for (const auto& l : p->lines)
      if (l->term != BURST) sum += l->credits;
  return sum;
}

/** Credits booked on one block of one Program, summed over its lines (looked up by a part of the path). */
double lineCredits(base::Ref<PriceBreakdown> b, std::string program, std::string block) {
  double sum = 0;
  for (const auto& p : b->programs) {
    if (p->id != program) continue;
    for (const auto& l : p->lines)
      if (l->block == block) sum += l->credits;
  }
  return sum;
}

/**
 * Two Operatives facing each other on the lane of the test map: seat 0 (team A) at (36, 17), seat 2 (team B)
 * `gap` metres to its right. The other two stand in their bases. Clear of structures and of the cover patch.
 */
base::Ref<Scene> duel(double gap, base::Ref<SceneOptions> options) {
  const auto s = scene(options);
  place(s, operative(s, 0), 36, 17);
  place(s, operative(s, 2), 36 + gap, 17);
  return s;
}

}  // namespace cl::sim
