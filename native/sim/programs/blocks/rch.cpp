// Recharge sources (spec v3 section 7): what restores charges. The survey has no ids for them; they form the
// axis `rch`. Each source turns events of the match into fill (a share of one charge) and tells the price
// function how many charges per minute it can deliver at most in play, discounted by what it demands and by how
// easily the opponent can deny it. Time demands nothing and cannot be denied, so it is the most expensive.
#include "sim/programs/blocks/rch.h"

#include "sim/content/rules.h"
#include "sim/context.h"
#include "sim/programs/blocks/common.h"
#include "sim/programs/charges.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

static ParamSpec classes(base::Array<std::string> def);
static ParamSpec count(std::string doc);
static double availability(base::Ref<Pricer> pr, std::string prefix, base::Array<std::string> list);
static double dronesPerMinute(base::Ref<Pricer> pr);
static double roundTrip(base::Array<base::Ref<CNode>> nodes);

static ParamSpec classes(base::Array<std::string> def) {
  return base::make<ParamSpecSet>({.kind = ParamSpecTag::set, .values = RECHARGE_CLASSES(), .def = def, .doc = "Target classes that count."});
}

static ParamSpec count(std::string doc) {
  return base::make<ParamSpecNumber>({.kind = ParamSpecTag::number, .min = 1, .max = 100, .def = 1, .integer = true, .unit = "", .doc = doc});
}

/** Availability of a set of classes: the chance that at least one of them is on offer. */
static double availability(base::Ref<Pricer> pr, std::string prefix, base::Array<std::string> list) {
  double miss = 1;
  for (const auto& c : list) miss *= 1 - pr->k(base::cat(prefix, ".", c));
  return 1 - miss;
}

/** Drones of one lane that die per minute on each side: wave size over wave interval, siege Drones included. */
static double dronesPerMinute(base::Ref<Pricer> pr) {
  const auto d = pr->rules->drones;
  double perWave = 0;
  for (const auto& part : d->wave) perWave += part->count;
  if (d->siegeEvery > 0) perWave += 1 / d->siegeEvery;
  return (perWave * 60 * pr->rules->tickRate) / d->waveInterval;
}

base::Ref<BlockSpec> rchTime() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "rch.time",
      .axis = "rch",
      .tier = 1,
      .category = Category::source,
      .status = BlockStatus::done,
      .summary = "A charge every so many seconds. Runs always, also while dead.",
      .params =
          {
              {"seconds", seconds(0.5, 600, "Seconds per charge.")},
          },
      .slots = {},
      .gain = [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<RechargeEvent> ev, base::Ref<ProgramState> /*ps*/) -> double {
        return ev->type == RechargeEventType::tick ? 1 / (n->p["seconds"].asNumber() * rt->ctx->rules->tickRate) : 0;
      },
      .rate = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<CompiledProgram> /*prog*/, double /*others*/) -> double {
        return (60 / n->p["seconds"].asNumber()) * pr->k("avail.time");
      },
  });
  return value;
}

base::Ref<BlockSpec> rchHit() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "rch.hit",
      .axis = "rch",
      .tier = 1,
      .category = Category::source,
      .status = BlockStatus::done,
      .summary = "A charge per so many direct hits on the named classes, by basic attacks, by Programs, or both.",
      .note = "Ticks of damage over time, passive Daemons and reflected damage are not hits. A hit that is fully absorbed by a shield still counts. "
              "Program hits never recharge the Program that dealt them or any other Program that recharges from Program hits, and one Program "
              "activation counts at most once per source.",
      .params =
          {
              {"count", count("Hits per charge.")},
              {"classes", classes({"enemyOperative"})},
              {"with", base::make<ParamSpecEnum>(
                           {.kind = ParamSpecTag::enum_, .values = {"attack", "program", "any"}, .def = "any", .doc = "Which hits count."})},
          },
      .slots = {},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            const auto classList = base::fromJson<base::Array<std::string>>(n->p["classes"]);
            if (n->p["with"].asString() == "program" && classList.every([](std::string c) { return c == "ownDrone"; })) {
              err("Programs cannot hit own Drones; add another target class or allow basic attacks");
            }
          },
      .gain = [=](base::Ref<Rt> /*rt*/, base::Ref<CNode> n, base::Ref<RechargeEvent> ev, base::Ref<ProgramState> ps) -> double {
        if (ev->type != RechargeEventType::hit || n->p["classes"].asArray().indexOf(ev->cls) < 0) return 0;
        const auto w = n->p["with"].asString();
        if ((w == "attack" && !ev->viaAttack) || (w == "program" && ev->viaAttack)) return 0;
        if (!ev->viaAttack) {
          // Structural rule (Feedback): a Program's own hits never recharge itself via rch.hit, and hits from
          // another Program that itself recharges from Program hits never feed rch.hit (breaking self and ping-pong loops).
          if (ev->programId == ps->prog->id || ev->fromHitRecharge) return 0;
          if (ev->act != base::none) {
            const auto key = base::cat("rch_hit:", ps->prog->id, ":", n->idx);
            if (base::truthy(ev->act->used.get(key).orElse(0))) return 0;
            ev->act->used.set(key, 1);
          }
        }
        return 1 / n->p["count"].asNumber();
      },
      .rate = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<CompiledProgram> /*prog*/, double /*others*/) -> double {
        // Basic attacks land on a class for a measured share of the attacks possible; Program hits are counted as
        // the most a build reaches per minute on that class. Both come from league telemetry (cli/rates.ts).
        const auto classList = base::fromJson<base::Array<std::string>>(n->p["classes"]);
        const auto w = n->p["with"].asString();
        double hits = 0;
        if (w != "program") hits += pr->stats->fireRate * 60 * availability(pr, "avail.hit", classList);
        if (w != "attack")
          for (const auto& c : classList) hits += pr->k(base::cat("max.programHit.", c));
        return hits / n->p["count"].asNumber();
      },
  });
  return value;
}

base::Ref<BlockSpec> rchLastHit() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "rch.last_hit",
      .axis = "rch",
      .tier = 1,
      .category = Category::source,
      .status = BlockStatus::done,
      .summary = "A charge per so many killing blows on the named classes (own Drones count as denies).",
      .params =
          {
              {"count", count("Killing blows per charge.")},
              {"classes", classes({"enemyDrone"})},
          },
      .slots = {},
      .gain = [=](base::Ref<Rt> /*rt*/, base::Ref<CNode> n, base::Ref<RechargeEvent> ev, base::Ref<ProgramState> /*ps*/) -> double {
        return ev->type == RechargeEventType::lastHit && n->p["classes"].asArray().indexOf(ev->cls) >= 0 ? 1 / n->p["count"].asNumber() : 0;
      },
      .rate = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<CompiledProgram> /*prog*/, double /*others*/) -> double {
        double perMinute = 0;
        for (const auto& c : base::fromJson<base::Array<std::string>>(n->p["classes"])) {
          const auto most = c == "enemyDrone" || c == "ownDrone" ? dronesPerMinute(pr)
                            : c == "enemyOperative"              ? pr->k("max.takedown")
                                                                 : pr->k(base::cat("max.lastHit.", c));
          perMinute += most * pr->k(base::cat("avail.lastHit.", c));
        }
        return perMinute / n->p["count"].asNumber();
      },
  });
  return value;
}

base::Ref<BlockSpec> rchTakedown() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "rch.takedown",
      .axis = "rch",
      .tier = 1,
      .category = Category::source,
      .status = BlockStatus::done,
      .summary = "A charge per so many kills or assists on enemy Operatives.",
      .params =
          {
              {"count", count("Takedowns per charge.")},
          },
      .slots = {},
      .gain = [=](base::Ref<Rt> /*rt*/, base::Ref<CNode> n, base::Ref<RechargeEvent> ev, base::Ref<ProgramState> /*ps*/) -> double {
        return ev->type == RechargeEventType::takedown ? 1 / n->p["count"].asNumber() : 0;
      },
      .rate = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<CompiledProgram> /*prog*/, double /*others*/) -> double {
        return (pr->k("max.takedown") * pr->k("avail.takedown")) / n->p["count"].asNumber();
      },
  });
  return value;
}

base::Ref<BlockSpec> rchDamageTaken() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "rch.damage_taken",
      .axis = "rch",
      .tier = 1,
      .category = Category::source,
      .status = BlockStatus::done,
      .summary = "A charge per so much actual Integrity lost to the named classes.",
      .note = "Counts actual Integrity lost after Plating, Firewall, shields and health floors (shield absorption never counts). Post-haste credited "
              "damage per Operative is capped at 0.35 maximum Integrity pools per rolling 15 s and 0.90 pools per rolling 60 s so defensive sustains "
              "cannot loop. Damage from structures counts for no class.",
      .params =
          {
              {"amount", base::make<ParamSpecNumber>(
                             {.kind = ParamSpecTag::number, .min = 10, .max = 5000, .unit = "Integrity", .doc = "Damage taken per charge."})},
              {"classes", classes({"enemyOperative"})},
          },
      .slots = {},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> /*nodes*/, base::Fn<void(std::string)> err) {
            if ((base::fromJson<base::Array<std::string>>(n->p["classes"])).every([](std::string c) { return c == "ownDrone"; })) {
              err("own Drones do not deal damage to their Operative; choose an enemy or neutral class");
            }
          },
      .gain = [=](base::Ref<Rt> /*rt*/, base::Ref<CNode> n, base::Ref<RechargeEvent> ev, base::Ref<ProgramState> /*ps*/) -> double {
        return ev->type == RechargeEventType::damageTaken && n->p["classes"].asArray().indexOf(ev->cls) >= 0 ? ev->amount / n->p["amount"].asNumber()
                                                                                                             : 0;
      },
      .rate = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<CompiledProgram> /*prog*/, double /*others*/) -> double {
        // Nobody can lose more per minute than the Integrity of the lives they can spend in it.
        const auto most = pr->stats->integrity * pr->k("damageTakenLives");
        return (most * availability(pr, "avail.damageTaken", base::fromJson<base::Array<std::string>>(n->p["classes"]))) / n->p["amount"].asNumber();
      },
  });
  return value;
}

base::Ref<BlockSpec> rchDistance() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "rch.distance",
      .axis = "rch",
      .tier = 1,
      .category = Category::source,
      .status = BlockStatus::done,
      .summary = "A charge per so many metres walked on the Operative's own feet.",
      .note = "Dashes, leaps, blinks, pushes and pulls do not count.",
      .params =
          {
              {"metres",
               base::make<ParamSpecNumber>({.kind = ParamSpecTag::number, .min = 5, .max = 2000, .unit = "m", .doc = "Metres per charge."})},
          },
      .slots = {},
      .gain = [=](base::Ref<Rt> /*rt*/, base::Ref<CNode> n, base::Ref<RechargeEvent> ev, base::Ref<ProgramState> /*ps*/) -> double {
        return ev->type == RechargeEventType::tick && ev->owner->alive ? ev->owner->walked / n->p["metres"].asNumber() : 0;
      },
      .rate = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<CompiledProgram> /*prog*/, double /*others*/) -> double {
        return (pr->stats->moveSpeed * 60 * pr->k("avail.distance")) / n->p["metres"].asNumber();
      },
  });
  return value;
}

base::Ref<BlockSpec> rchStill() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "rch.still",
      .axis = "rch",
      .tier = 1,
      .category = Category::source,
      .status = BlockStatus::done,
      .summary = "A charge per so many seconds of standing still (alive, not moved since the last tick).",
      .params =
          {
              {"seconds", seconds(0.5, 120, "Seconds of standing still per charge.")},
          },
      .slots = {},
      .gain = [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<RechargeEvent> ev, base::Ref<ProgramState> /*ps*/) -> double {
        if (ev->type != RechargeEventType::tick || !ev->owner->alive || ev->owner->stillSince > rt->world->tick) return 0;
        return 1 / (n->p["seconds"].asNumber() * rt->ctx->rules->tickRate);
      },
      .rate = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<CompiledProgram> /*prog*/, double /*others*/) -> double {
        return (60 * pr->k("avail.still")) / n->p["seconds"].asNumber();
      },
  });
  return value;
}

base::Ref<BlockSpec> rchCover() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "rch.cover",
      .axis = "rch",
      .tier = 1,
      .category = Category::source,
      .status = BlockStatus::done,
      .summary = "A charge per so many seconds spent inside a cover patch.",
      .params =
          {
              {"seconds", seconds(0.5, 120, "Seconds in cover per charge.")},
          },
      .slots = {},
      .gain = [=](base::Ref<Rt> rt, base::Ref<CNode> n, base::Ref<RechargeEvent> ev, base::Ref<ProgramState> /*ps*/) -> double {
        if (ev->type != RechargeEventType::tick || !ev->owner->alive || ev->owner->coverId == -1) return 0;
        return 1 / (n->p["seconds"].asNumber() * rt->ctx->rules->tickRate);
      },
      .rate = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<CompiledProgram> /*prog*/, double /*others*/) -> double {
        return (60 * pr->k("avail.cover")) / n->p["seconds"].asNumber();
      },
  });
  return value;
}

/** Seconds a returning shot of the Program needs out and back, or 0 if the Program has none. */
static double roundTrip(base::Array<base::Ref<CNode>> nodes) {
  double best = 0;
  for (const auto& n : nodes) {
    if (n->block != "hit.return") continue;
    const auto line = nodes[n->parent];
    const auto t = (2 * line->p["range"].asNumber()) / line->p["speed"].asNumber();
    if (best == 0 || t < best) best = t;
  }
  return best;
}

base::Ref<BlockSpec> rchCatch() {
  static thread_local const base::Ref<BlockSpec> value = base::make<BlockSpec>({
      .id = "rch.catch",
      .axis = "rch",
      .tier = 1,
      .category = Category::source,
      .status = BlockStatus::done,
      .summary = "A charge per so many catches of the Program's own returning shot (hit.return).",
      .params =
          {
              {"count",
               base::make<ParamSpecNumber>(
                   {.kind = ParamSpecTag::number, .min = 1, .max = 10, .def = 1, .integer = true, .unit = "", .doc = "Catches per charge."})},
          },
      .slots = {},
      .checkProgram =
          [=](base::Ref<CNode> /*n*/, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string)> err) {
            if (roundTrip(nodes) <= 0) err("this Program has no returning shot to catch; give a del.line the hit rule hit.return");
          },
      .gain = [=](base::Ref<Rt> /*rt*/, base::Ref<CNode> n, base::Ref<RechargeEvent> ev, base::Ref<ProgramState> ps) -> double {
        return ev->type == RechargeEventType::catch_ && ev->programId == ps->prog->id ? 1 / n->p["count"].asNumber() : 0;
      },
      .rate = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<CompiledProgram> prog, double others) -> double {
        const auto trip = roundTrip(prog->nodes);
        if (trip <= 0 || others <= 0) return 0;
        // Every use can come back as a share q of a charge: the other sources' rate U grows to U / (1 - q),
        // but never beyond one use per round trip of the shot.
        const auto q = pr->k("avail.catch") / n->p["count"].asNumber();
        const auto cap = 60 / (trip + prog->castSeconds + 0.1);
        const auto total = q >= 1 ? cap : base::min(cap, others / (1 - q));
        return base::max(0, total - others);
      },
      .feedback = true,
  });
  return value;
}

}  // namespace cl::sim
