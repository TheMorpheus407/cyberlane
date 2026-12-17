// Triggers (trg.*), stacks (stk.*), recharge changes (cd.*) and conditions (cnd.*).
// Triggers are fired by the runtime (programs/runtime.ts); they define when and what, and how often for the price.
#include "sim/programs/blocks/trg.h"

#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/blocks/triggers.h"
#include "sim/programs/charges.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/status.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

static std::string stackKey(double seat, std::string key);
static bool affected(base::Ref<CNode> n, std::string own, std::string other);

base::Ref<BlockSpec> trgOnAttackHit() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "trg.on_attack_hit",
      .axis = "trg",
      .tier = 1,
      .category = Category::trigger,
      .status = BlockStatus::done,
      .summary = "Fires when a basic attack of the owner lands, and on Program hits in proportion to their proc coefficient.",
      .note = "`every` makes it fire on every n-th hit only (trg.every_nth of the survey). No randomness: a proc coefficient of 0.5 means every "
              "second Program hit. `chain` is the finite number of times the Daemon may re-enter one causal chain; a Daemon that can trigger itself "
              "must state it.",
      .params =
          {{"every",
            base::make<ParamSpecNumber>(
                {.kind = ParamSpecTag::number, .min = 1, .max = 20, .def = 1, .integer = true, .unit = "hits", .doc = "Fires on every n-th hit."})},
           {"chain", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                  .min = 0,
                                                  .max = 20,
                                                  .integer = true,
                                                  .optional = true,
                                                  .unit = "re-entries",
                                                  .doc = "How often it may fire again inside a chain it is already part of."})},
           {"side", base::make<ParamSpecEnum>({.kind = ParamSpecTag::enum_, .values = {"enemy"}, .def = "enemy", .doc = "Hits on enemies."})},
           {"affects", base::make<ParamSpecSet>({.kind = ParamSpecTag::set,
                                                 .values = {"operative", "drone", "neutral", "structure"},
                                                 .def = base::Array<std::string>{"operative", "drone", "neutral"},
                                                 .doc = "Unit classes whose hits count."})}},
      .slots = {{"effects", unitSlot("what happens to the unit that was hit; helpful effects (a shield, a heal) are the owner's", true)}},
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            // A basic attack is a targeted delivery at attack range. Attacks on Drones are part of how often the
            // trigger fires (the attack uptime), so they are not counted a second time.
            // Priced where it works: for the classes the trigger names, with the share of attacks that land on each
            // (measured). The Daemon's `g` counts the attacks on Operatives; Drones and structures are set against it.
            const auto e = deliver(pr, n, env, reach(pr, pr->stats->attackRange) * pr->k("onHitFactor"), 1, 1);
            const auto a = n->p["affects"].asArray();
            const bool hasDrone = a.indexOf("drone") >= 0;
            const bool hasNeutral = a.indexOf("neutral") >= 0;
            // On-hit Daemons deal full lane-wave clear on Drones (matching weapon Augments' attackDroneValue against
            // unarmoured Drones) plus a modest camp-clear term for neutrals, keeping per-charge Operative value above
            // Drone value so adding charges stays strictly monotonic.
            const double onHitDrone = pr->k("attackDroneValue") * pr->k("onHitDroneFactor");
            const double waveWeight = (hasDrone ? onHitDrone : 0) + (hasNeutral ? onHitDrone * 0.15 : 0);
            if (pr->chargedTrigger && pr->g > 0) {
              const double rawDrones = (pr->stats->fireRate * 60 * pr->k("attackOnDrones")) / (n->p["every"].asNumber());
              const auto waveUses = base::min(rawDrones, pr->uses);
              e->pve = waveWeight > 0 ? (waveWeight * waveUses) / pr->g : 0;
            } else {
              e->pve = waveWeight > 0 ? (waveWeight * pr->k("attackOnDrones")) / pr->k("attackOnOperatives") : 0;
            }
            e->siege =
                a.indexOf("structure") >= 0 ? pr->k("structureValue") * pr->rules->programs->structureDamageFactor * pr->k("attackOnStructures") : 0;
            return pr->slot(n, "effects", e);
          },
      .listens = "hit",
  });
  return value;
}

base::Ref<BlockSpec> trgPeriodic() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "trg.periodic",
      .axis = "trg",
      .tier = 2,
      .category = Category::trigger,
      .status = BlockStatus::done,
      .summary = "Fires on a fixed interval while the owner is alive.",
      .note = "Its children run at the owner's place without an aim: areas around the owner, effects on the owner, conditions.",
      .params = {{"seconds", seconds(0.25, 120, "Interval.")}},
      .slots = {{"effects", base::make<SlotSpec>({.accepts = {Category::delivery, Category::action, Category::effect, Category::condition},
                                                  .many = true,
                                                  .required = true,
                                                  .target = SlotSpecTarget::none,
                                                  .doc = "what runs on every interval"})}},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string)> err) {
            checkAimless(base::make<CheckAimlessN>({.kids = n->kids}), nodes.map([](base::Ref<CNode> node) {
              return base::make<CheckAimlessNodes>(
                  {.block = node->block,
                   .kids = node->kids,
                   .spec = base::make<CheckAimlessNodesSpec>(
                       {.aim = node->spec->aim.has() ? base::Opt<std::string>(base::str(*node->spec->aim)) : base::none})});
            }),
                         err);
          },
      .price = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) { return pr->slot(n, "effects", env); },
  });
  return value;
}

static std::string stackKey(double seat, std::string key) {
  return base::cat(seat, ":stk:", key);
}

base::Ref<BlockSpec> stkStack() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "stk.stack",
      .axis = "stk",
      .tier = 1,
      .category = Category::effect,
      .status = BlockStatus::done,
      .summary = "Stacks and marks on the unit hit or on the owner: add, decay, threshold with consumption, or consume all.",
      .note = "Stacks belong to their owner and their `key`: two Programs of one player that use the same key share the stacks. Every add refreshes "
              "the duration. At the threshold the stacks are consumed and `onThreshold` runs on the unit that was hit; `op: consume` takes all "
              "stacks and runs `onConsume` with their number (for `perStack` amounts).",
      .params = {{"key", base::make<ParamSpecKey>({.kind = ParamSpecTag::key, .doc = "Name of the stack; shared by the owner's Programs."})},
                 {"on", base::make<ParamSpecEnum>(
                            {.kind = ParamSpecTag::enum_, .values = {"target", "self"}, .def = "target", .doc = "Who carries the stacks."})},
                 {"op", base::make<ParamSpecEnum>(
                            {.kind = ParamSpecTag::enum_, .values = {"add", "consume"}, .def = "add", .doc = "Add stacks, or consume all of them."})},
                 {"add", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                      .min = 1,
                                                      .max = 10,
                                                      .def = 1,
                                                      .integer = true,
                                                      .unit = "stacks",
                                                      .doc = "Stacks added per application."})},
                 {"max", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                      .min = 1,
                                                      .max = 99,
                                                      .def = 99,
                                                      .integer = true,
                                                      .unit = "stacks",
                                                      .doc = "Largest number of stacks; for `op: consume` the most it cashes in."})},
                 {"seconds", seconds(0.5, 120, "Time after the last add until the stacks are gone.", 5)},
                 {"threshold", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                            .min = 1,
                                                            .max = 99,
                                                            .integer = true,
                                                            .optional = true,
                                                            .unit = "stacks",
                                                            .doc = "Count at which the stacks are consumed and onThreshold runs."})}},
      .slots = {{"onAdd", unitSlot("what happens on each stack added, with the new stack count in stacks (on the holder)")},
                {"onThreshold", unitSlot("what happens when the threshold is reached")},
                {"onConsume", unitSlot("what happens when stacks are consumed by `op: consume`")}},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            if (n->p.get("on").orElse(base::Json{}) == "target" && !n->hasUnit)
              err("stacks \"on: target\" need a unit; put the block inside a delivery or a trigger, or use \"on: self\"");
            if (n->p.get("op").orElse(base::Json{}) == "add" && n->kids["onThreshold"].length() > 0 &&
                n->p.get("threshold").orElse(base::Json{}) == base::Json{})
              err("onThreshold needs a threshold");
            if (n->p.get("op").orElse(base::Json{}) == "add" && n->kids["onConsume"].length() > 0) err("onConsume belongs to \"op: consume\"");
            if (n->p.get("op").orElse(base::Json{}) == "consume" && n->kids["onAdd"].length() > 0) err("onAdd belongs to \"op: add\"");
            if (n->p.get("op").orElse(base::Json{}) == "consume" && n->kids["onConsume"].length() == 0)
              err("\"op: consume\" needs something in onConsume");
            if (n->p.get("threshold").orElse(base::Json{}) != base::Json{} && (n->p["threshold"].asNumber()) > (n->p["max"].asNumber()))
              err("the threshold is above the cap");
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            const auto holder =
                n->p.get("on").orElse(base::Json{}) == "self" ? (o->alive ? base::Opt<base::Ref<Entity>>(o) : base::none) : liveUnit(rt, c->targetId);
            if (!holder) return;
            const std::string key = stackKey(x->seat, n->p["key"].asString());
            const auto s = findStatus(rt, holder->id, key);
            const double have = s ? s->value : 0;
            const auto k = childCtx(c);
            if (n->p.get("op").orElse(base::Json{}) == "consume") {
              if (have < 1) return;
              removeStatuses(rt, [&](base::Ref<Status> q) { return q == *s; });
              // The consumer's own cap bounds what it can cash in, whatever the Programs that add stacks allow.
              k->stacks = base::min(have, n->p["max"].asNumber());
              run(rt, x, n, "onConsume", k);
              return;
            }
            const auto count = base::min(n->p["max"].asNumber(), have + (n->p["add"].asNumber()));
            const base::Opt<double> threshold =
                n->p.get("threshold").orElse(base::Json{}) != base::Json{} ? base::Opt<double>(n->p["threshold"].asNumber()) : base::none;
            if (threshold.has() && count >= *threshold) {
              if (s) removeStatuses(rt, [&](base::Ref<Status> q) { return q == *s; });
              k->stacks = *threshold;
              run(rt, x, n, "onThreshold", k);
              return;
            }
            addStatus(rt, x, n, *holder, StatusKind::stack,
                      base::make<StatusOptions>({.value = count, .ticks = holdTicks(rt, c, n->p["seconds"].asNumber()), .key = key}));
            if (n->kids["onAdd"].length() > 0) {
              k->targetId = holder->id;
              k->x = holder->x;
              k->y = holder->y;
              k->stacks = count;
              run(rt, x, n, "onAdd", k);
            }
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const double before = pr->stacks;
            double v = 0;
            if (n->p.get("op").orElse(base::Json{}) == "consume") {
              // Priced at the reference number of stacks a well-used consumer finds, plus a share of what its cap
              // allows beyond that: a higher cap costs more.
              const double max = n->p["max"].asNumber();
              const auto ref = base::min(max, pr->k("refStacks"));
              pr->stacks = ref + pr->k("stacksBeyondRef") * (base::min(max, pr->k("stacksCap")) - ref);
              // However many units the delivery reaches, only those that carry stacks are affected: about as many as
              // one player can keep marked at a time.
              v = pr->slot(n, "onConsume", scale(env, base::min(1, pr->k("stackCarriers") / env->units)));
            } else {
              const double secs = n->p["seconds"].asNumber();
              const double keepMul = 0.7 + 0.6 * (secs / (secs + 6));
              if (n->kids["onAdd"].length() > 0) {
                const double max = n->p["max"].asNumber();
                const double add = n->p["add"].asNumber();
                const auto ref = base::min(max, pr->k("refStacks"));
                const double reached = ref + pr->k("stacksBeyondRef") * (base::min(max, pr->k("stacksCap")) - ref);
                pr->stacks = 0.5 * (base::min(max, add) + reached);
                v += pr->slot(n, "onAdd", scale(env, keepMul));
              }
              if (n->p.get("threshold").orElse(base::Json{}) != base::Json{}) {
                const auto hits = base::ceil((n->p["threshold"].asNumber()) / (n->p["add"].asNumber()));
                const double f = (pr->k("stackKeep") / hits) * keepMul;
                pr->stacks = n->p["threshold"].asNumber();
                v += pr->slot(n, "onThreshold", scale(env, f));
              }
            }
            pr->stacks = before;
            return v;
          },
  });
  return value;
}

static bool affected(base::Ref<CNode> n, std::string own, std::string other) {
  const std::string scope = n->p["scope"].asString();
  return scope == "all" || (scope == "self" ? own == other : own != other);
}

base::Ref<BlockSpec> cdReduce() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cd.reduce",
      .axis = "cd",
      .tier = 2,
      .category = Category::action,
      .status = BlockStatus::done,
      .summary = "Adds recharge progress to the owner's Programs: a share of a charge, or seconds of their time recharge.",
      .note = "`seconds` only helps Programs that have a time source (it adds seconds divided by that source's seconds). Nothing is banked beyond "
              "the maximum number of charges.",
      .params = {{"scope", base::make<ParamSpecEnum>({.kind = ParamSpecTag::enum_,
                                                      .values = {"self", "others", "all"},
                                                      .def = "self",
                                                      .doc = "This Program, the owner's other Programs, or all of them."})},
                 {"seconds", seconds(0, 120, "Seconds of time recharge added.", 0)},
                 {"fill",
                  base::make<ParamSpecNumber>(
                      {.kind = ParamSpecTag::number, .min = 0, .max = 1, .def = 0, .unit = "share of a charge", .doc = "Share of a charge added."})}},
      .slots = {},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            if (n->p.get("seconds").orElse(base::Json{}) == 0 && n->p.get("fill").orElse(base::Json{}) == 0) err("give it \"seconds\" or \"fill\"");
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> /*c*/, base::Ref<Exec> x) {
            const auto player = rt->world->players[x->seat];
            for (const auto& ps : player->programs) {
              if (!affected(n, x->prog->id, ps->prog->id) || ps->prog->maxCharges == 0) continue;
              // Structural rule (Feedback): cd.reduce never accelerates another cooldown-accelerating Program.
              if (ps->prog->id != x->prog->id && programHasCooldownAccel(ps->prog)) continue;
              double gain = n->p["fill"].asNumber();
              if ((n->p["seconds"].asNumber()) > 0) {
                for (const auto& src : ps->prog->sources)
                  if (src->block == "rch.time") gain += (n->p["seconds"].asNumber()) / (src->p["seconds"].asNumber());
              }
              addFill(ps, gain);
            }
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            // Worth what the extra uses of the affected Programs are worth (price.ts), plus a small baseline for innate/future charges.
            const double secs = n->p["seconds"].asNumber();
            const double fill = n->p["fill"].asNumber();
            const double w = env->w > 0 ? env->w : env->fire;
            pr->boost(n, n->p["scope"].asString(), secs, fill, env->n > 0 ? env->n : env->fire, n->hasUnit);
            return pr->k("cdReduceBase") * (secs / 10 + fill) * w;
          },
  });
  return value;
}

base::Ref<BlockSpec> cndHp() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cnd.hp",
      .axis = "cnd",
      .tier = 2,
      .category = Category::condition,
      .status = BlockStatus::done,
      .summary = "Runs `then` if the Integrity share of the target or of the owner is below or above a threshold, else `else`.",
      .note = "Checked when the node resolves (v2 section 53).",
      .params = {{"who", base::make<ParamSpecEnum>(
                             {.kind = ParamSpecTag::enum_, .values = {"target", "self"}, .def = "target", .doc = "Whose Integrity is read."})},
                 {"below", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                        .min = 0.01,
                                                        .max = 1,
                                                        .optional = true,
                                                        .unit = "share",
                                                        .doc = "True if the share is at or below this."})},
                 {"above", base::make<ParamSpecNumber>({.kind = ParamSpecTag::number,
                                                        .min = 0,
                                                        .max = 0.99,
                                                        .optional = true,
                                                        .unit = "share",
                                                        .doc = "True if the share is at or above this."})}},
      .slots = {{"then", base::make<SlotSpec>({.accepts = {Category::delivery, Category::action, Category::effect, Category::condition},
                                               .many = true,
                                               .target = SlotSpecTarget::inherit,
                                               .doc = "runs if the condition holds"})},
                {"else", base::make<SlotSpec>({.accepts = {Category::delivery, Category::action, Category::effect, Category::condition},
                                               .many = true,
                                               .target = SlotSpecTarget::inherit,
                                               .doc = "runs if it does not"})}},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            if ((n->p.get("below").orElse(base::Json{}) == base::Json{}) == (n->p.get("above").orElse(base::Json{}) == base::Json{}))
              err("give exactly one of \"below\" and \"above\"");
            if (n->p.get("who").orElse(base::Json{}) == "target" && !n->hasUnit)
              err("\"who: target\" needs a unit; put the condition inside a delivery or a trigger");
            if (n->kids["then"].length() + n->kids["else"].length() == 0) err("a condition needs something in then or else");
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto u = n->p.get("who").orElse(base::Json{}) == "self" ? ownerOf(rt, x) : liveUnit(rt, c->targetId);
            if (!u || !u->alive) return;
            const double share = u->maxHp > 0 ? u->hp / u->maxHp : 0;
            const bool holds =
                n->p.get("below").orElse(base::Json{}) != base::Json{} ? share <= (n->p["below"].asNumber()) : share >= (n->p["above"].asNumber());
            run(rt, x, n, holds ? "then" : "else", c);
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            // Both branches are floored and high-HP branches reflect that fights begin at full Integrity.
            const double floor = pr->k("conditionFloor");
            const std::string who = n->p["who"].asString();
            const double highFloor = who == "self" ? 0.35 : 0.25;
            // A hit kept for a target that is already low lands when a kill is decided: its share of the full price
            // is the threshold plus `executeShare` of the rest (0 = the threshold alone, 1 = as if unconditional).
            const double execute = who == "target" ? pr->k("executeShare") : 0;
            const auto lowBase = [&](double t) {
              return (t >= 0.2 ? t : floor + ((0.2 - floor) / 0.2) * t);
            };
            const auto lowProb = [&](double t) {
              return lowBase(t) + execute * (1 - lowBase(t));
            };
            const auto highProb = [&](double t) {
              return highFloor + (1 - highFloor) * (1 - t);
            };
            double pThen = base::NaN;
            double pElse = base::NaN;
            std::string key;
            if (n->p.get("below").orElse(base::Json{}) != base::Json{}) {
              const double b = n->p["below"].asNumber();
              pThen = lowProb(b);
              pElse = highProb(b);
              key = base::cat("cnd.hp:", who, ":below");
            } else {
              const double a = n->p["above"].asNumber();
              pThen = highProb(a);
              pElse = lowProb(a);
              key = base::cat("cnd.hp:", who, ":above");
            }
            const double thenPrice = pr->slot(n, "then", branchEnv(pr, env, pThen, base::cat(key, ":then")));
            return thenPrice + pr->slot(n, "else", branchEnv(pr, env, pElse, base::cat(key, ":else")));
          },
  });
  return value;
}

base::Ref<BlockSpec> cndTimeInState() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "cnd.time_in_state",
      .axis = "cnd",
      .tier = 2,
      .category = Category::condition,
      .status = BlockStatus::partial,
      .summary = "Runs `then` if the owner has been in a state for a time, else `else`: undamaged, standing still, or in cover.",
      .note = "Only states of the owner exist. Missing: states of the target (time inside a zone, time tethered).",
      .params = {{"state",
                  base::make<ParamSpecEnum>({.kind = ParamSpecTag::enum_, .values = {"undamaged", "still", "inCover"}, .doc = "The state."})},
                 {"seconds", seconds(0.5, 60, "How long the state must have lasted.")}},
      .slots = {{"then", base::make<SlotSpec>({.accepts = {Category::delivery, Category::action, Category::effect, Category::condition},
                                               .many = true,
                                               .target = SlotSpecTarget::inherit,
                                               .doc = "runs if the condition holds"})},
                {"else", base::make<SlotSpec>({.accepts = {Category::delivery, Category::action, Category::effect, Category::condition},
                                               .many = true,
                                               .target = SlotSpecTarget::inherit,
                                               .doc = "runs if it does not"})}},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            if (n->kids["then"].length() + n->kids["else"].length() == 0) err("a condition needs something in then or else");
          },
      .resolve =
          [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<Exec> x) {
            const auto o = ownerOf(rt, x);
            if (!o->alive) return;
            const double need = (n->p["seconds"].asNumber()) * rt->ctx->rules->tickRate;
            const double tick = rt->world->tick;
            double since = tick;
            if (n->p.get("state").orElse(base::Json{}) == "undamaged")
              since = base::max(o->hurtTick, o->aliveSince);
            else if (n->p.get("state").orElse(base::Json{}) == "still")
              since = o->stillSince;
            else
              since = o->coverId == -1 ? tick : o->coverSince;
            run(rt, x, n, tick - since >= need ? "then" : "else", c);
          },
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const std::string state = n->p["state"].asString();
            const double p = pr->k(base::cat("cnd.state.", state));
            const double thenPrice = pr->slot(n, "then", branchEnv(pr, env, p, base::cat("cnd.time_in_state:", state, ":then")));
            return thenPrice + pr->slot(n, "else", branchEnv(pr, env, 1 - p, base::cat("cnd.time_in_state:", state, ":else")));
          },
  });
  return value;
}

}  // namespace cl::sim
