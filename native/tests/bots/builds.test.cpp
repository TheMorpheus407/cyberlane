// Bots with Programs: the builds are legal and affordable, the bots buy them through quotes and use them, and
// the dodging bot behaves as the price function's reference model says a dodging target does.
#include <tuple>

#include "base/test.h"
#include "bots/api.h"
#include "bots/bots/builder.h"
#include "bots/brain.h"
#include "bots/builds.h"
#include "bots/index.h"
#include "bots/shop.h"
#include "sim/context.h"
#include "sim/pricing/preview.h"
#include "sim/pricing/reference.h"
#include "sim/shop/index.h"
#include "sim/shop/offers.h"
#include "sim/systems/commands.h"
#include "sim/systems/step.h"
#include "sim/view/view.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::bots {

static base::Ref<Bot> bot(base::Ref<sim::Scene> s, std::string type, double seat, double seed = 7);
static void play(base::Ref<sim::Scene> s, base::Array<base::Null<base::Ref<Bot>>> bots, double windows,
                 base::Opt<base::Fn<void(double, sim::Command)>> onCommand = base::none);
static bool shotHits(double distance, double speed, double width, double castTime);
static base::Ref<Bot> dodgeOnly(base::Ref<sim::Scene> s, double seat);

static base::Ref<Bot> bot(base::Ref<sim::Scene> s, std::string type, double seat, double seed) {
  const auto p = s->world->players[seat];
  return createBot(type, base::make<BotInit>({.seat = seat,
                                              .team = sim::teamName(p->team),
                                              .slot = p->slot,
                                              .teamSize = s->ctx->teamSize,
                                              .seed = seed,
                                              .tickRate = s->ctx->rules->tickRate,
                                              .windowTicks = s->ctx->windowTicks,
                                              .map = s->ctx->map,
                                              .balance = s->ctx->balance,
                                              .mode = s->ctx->mode,
                                              .pricing = sim::DEFAULT_PRICING(),
                                              .lane = "mid"}));
}

/** Runs windows the way the match runner does: view in, commands out, nothing else. */
static void play(base::Ref<sim::Scene> s, base::Array<base::Null<base::Ref<Bot>>> bots, double windows,
                 base::Opt<base::Fn<void(double, sim::Command)>> onCommand) {
  for (double w = 0; w < windows && s->world->winner == -1; w++) {
    for (double seat = 0; seat < bots.length(); seat++) {
      const auto b = bots[seat];
      if (!b) continue;
      for (const auto& cmd : b->onWindow(sim::buildPlayerView(s->ctx, s->world, seat))) {
        test::ok(sim::isWellFormed(base::toJson(cmd)), base::cat("seat ", seat, " sent a malformed command: ", base::stringify(cmd)));
        test::ok(sim::submitCommand(s->ctx, s->world, seat, base::toJson(cmd)), "accepted into the buffer");
        if (onCommand) (*onCommand)(seat, cmd);
      }
    }
    for (double i = 0; i < s->ctx->windowTicks; i++) sim::step(s->ctx, s->world);
  }
}

CL_TEST("builds: every opening is a sequence of legal builds, and its first Program is affordable from the start") {
  const auto preview = sim::createPreview(sim::loadBalance(), sim::DEFAULT_PRICING(), 3);
  const double START = sim::loadBalance()->credits->start;
  test::deepEqual(BUILD_NAMES().slice().sort(), BUILDS().keys().sort());
  for (const auto& name : BUILD_NAMES()) {
    const auto spec = BUILDS()[name];
    const auto build = base::make<sim::Build>({.augments = {}, .programs = {}});
    double last = 0;
    bool first = true;
    for (const auto& stepOf : spec->opening) {
      if (const auto stepOfProgram = stepOf.tryAs<StepProgram>())
        build->programs.push(stepOfProgram->program);
      else if (const auto stepOfReplace = stepOf.tryAs<StepReplace>())
        build->programs.push(stepOfReplace->program);
      else if (const auto stepOfAugment = stepOf.tryAs<StepAugment>())
        build->augments.set(stepOfAugment->augment, build->augments.get(stepOfAugment->augment).orElse(0) + 1);
      const double p = preview->price(base::toJson(build));
      test::ok(p >= 0, base::cat(name, ": opening step ", base::slice(base::stringify(stepOf), 0, 40), " is a legal build"));
      test::ok(p >= last, base::cat(name, ": prices only go up along the opening"));
      if (first) test::ok(p <= START, base::cat(name, ": the first purchase costs ", p, ", within the ", START, " starting Credits"));
      first = false;
      last = p;
    }
    for (const auto& k : spec->kit) {
      test::ok(spec->opening.some([&](Step o) {
        if (const auto oProgram = o.tryAs<StepProgram>()) return oProgram->program->id == k->id;
        if (const auto oReplace = o.tryAs<StepReplace>()) return oReplace->program->id == k->id;
        return false;
      }),
               base::cat(name, ": tactic for ", k->id, " has its Program"));
    }
  }
}

CL_TEST("builds: a bot buys its opening with bound quotes and no transaction is refused") {
  for (const auto& name : base::Array<std::string>{"poke", "tank"}) {
    const auto s = sim::scene(base::make<sim::SceneOptions>({.waves = true, .armedStructures = true}));
    const base::Array<base::Null<base::Ref<Bot>>> bots{bot(s, name, 0), base::none, base::none, base::none};
    const base::Array<std::string> refused{};
    double bound = 0;
    s->world->players[0]->credits = 3000;
    play(s, bots, 40, [&](double /*seat*/, sim::Command cmd) {
      if (cmd.is<sim::CommandCommit>() && cmd.as<sim::CommandCommit>()->quote) bound++;
    });
    for (const auto& ev : s->world->seatEvents[0]) {
      if (const auto evRejected = ev.tryAs<sim::ViewEventRejected>()) refused.push(evRejected->reason);
    }
    const auto p = s->world->players[0];
    test::ok(bound >= 1, base::cat(name, ": commits carry the quote they rely on"));
    test::ok(p->build->programs.length() >= 3,
             base::cat(name, ": bought ", p->build->programs.map([](base::Ref<sim::ProgramDef> d) { return d->id; }).join(", ")));
    test::equal(p->spent, p->price, base::cat(name, ": paid exactly the price of the build"));
    test::deepEqual(refused, base::Array<std::string>{});
    test::ok(p->revision <= 2, base::cat(name, ": one transaction for everything it could afford, not one per window"));
  }
}

CL_TEST("builds: the bots use their Programs in a fight") {
  const auto s = sim::scene(base::make<sim::SceneOptions>({.waves = false}));
  const base::Record<double> used{};
  const base::Array<base::Null<base::Ref<Bot>>> bots{bot(s, "burst", 0), base::none, bot(s, "tank", 2), base::none};
  for (const auto& seat : base::Array<double>{0, 2}) s->world->players[seat]->credits = 4000;
  play(s, bots, 12);
  // Both have shopped in their bases. Put them face to face with full charges.
  sim::place(s, sim::operative(s, 0), 36, 17);
  sim::place(s, sim::operative(s, 2), 42, 17);
  for (const auto& seat : base::Array<double>{0, 2}) sim::recharge(s, seat);
  play(s, bots, 120, [&](double seat, sim::Command cmd) {
    if (const auto cmdCast = cmd.tryAs<sim::CommandCast>()) {
      const auto key = base::cat(seat, ":", cmdCast->program);
      used.set(key, used.get(key).orElse(0) + 1);
    }
  });
  test::ok(used.get("0:lock").orElse(base::NaN) >= 1 && used.get("0:spike").orElse(base::NaN) >= 1,
           base::cat("burst casts its stun and its nuke: ", base::stringify(used)));
  test::ok(used.get("2:bulwark").orElse(base::NaN) >= 1, base::cat("the tank shields itself when hurt: ", base::stringify(used)));
}

CL_TEST("builds: a bot goes home by Uplink when the way is long and nobody is near") {
  const auto s = sim::scene(base::make<sim::SceneOptions>({.waves = false}));
  const auto b = bot(s, "poke", 0);
  s->world->players[0]->credits = 800;
  play(s, {b}, 12);
  const auto e = sim::operative(s, 0);
  test::ok(s->world->players[0]->build->programs.some([](base::Ref<sim::ProgramDef> d) { return d->id == "uplink"; }));
  sim::recharge(s, 0);
  // 32 m from home, outside the enemy tower's reach, with enough Credits to want to shop.
  sim::place(s, e, 38, 17);
  s->world->players[0]->credits = 5000;
  double casts = 0;
  double moves = 0;
  play(s, {b}, 38, [&](double /*seat*/, sim::Command cmd) {
    if (cmd.is<sim::CommandCast>() && cmd.as<sim::CommandCast>()->program == "uplink") casts++;
    if (cmd.is<sim::CommandMove>()) moves++;
  });
  test::equal(casts, 1, "it channels once");
  test::equal(moves, 0, "and holds still: a step would end the channel");
  test::ok(base::abs(e->x - 38) < 0.01, "3.8 s in: still channelling where it stood");
  play(s, {b}, 8);
  test::ok(e->x < 12, base::cat("home after the 4 s channel; the walk would have taken 6.4 s: x = ", e->x));
  play(s, {b}, 10);
  test::ok(s->world->players[0]->revision >= 2, "where it shops");
}

// ---- the dodging bot against the reference model ---------------------------------------------------------------

/** Fires one shot at a dodging bot standing `distance` metres away; returns true if it hit. */
static bool shotHits(double distance, double speed, double width, double castTime) {
  const auto s = sim::duel(distance);
  const auto target = sim::operative(s, sim::B);
  // Along y = 15.5 there is room to step out to either side without a structure in the way.
  sim::place(s, sim::operative(s, sim::A), 30, 15.5);
  sim::place(s, target, 30 + distance, 15.5);
  sim::equip(
      s, sim::A,
      {sim::active("shot",
                   {base::JsonObject{{"block", "del.line"},
                                     {"range", 40},
                                     {"width", width},
                                     {"speed", speed},
                                     {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}, {"type", "override"}}}}}},
                   {{"castTime", castTime}})});
  // The dodging part of the dodger alone: no lane to play, nothing to do but step out.
  const auto dodger = dodgeOnly(s, sim::B);
  bool hit = false;
  sim::submitCommand(s->ctx, s->world, sim::A, base::JsonObject{{"type", "cast"}, {"program", "shot"}, {"x", target->x}, {"y", target->y}});
  for (double w = 0; w < 80 && !hit; w++) {
    for (const auto& cmd : dodger->onWindow(sim::buildPlayerView(s->ctx, s->world, sim::B))) {
      sim::submitCommand(s->ctx, s->world, sim::B, base::toJson(cmd));
    }
    hit = sim::totalDamage(sim::runLog(s, s->ctx->windowTicks), target) > 0;
  }
  return hit;
}

static base::Ref<Bot> dodgeOnly(base::Ref<sim::Scene> s, double seat) {
  const auto p = s->world->players[seat];
  return createDodgeOnly(base::make<BotInit>({.seat = seat,
                                              .team = sim::teamName(p->team),
                                              .slot = p->slot,
                                              .teamSize = s->ctx->teamSize,
                                              .seed = 7,
                                              .tickRate = s->ctx->rules->tickRate,
                                              .windowTicks = s->ctx->windowTicks,
                                              .map = s->ctx->map,
                                              .balance = s->ctx->balance,
                                              .mode = s->ctx->mode,
                                              .lane = "mid"}));
}

CL_TEST("dodger: a shot hits it inside the safe distance of the reference model and misses beyond it") {
  // The price function's model: radius 0.5 m, speed 5 m/s, reaction two command windows (0.2 s).
  const base::Array<std::tuple<double, double, double>> cases{{20, 1.2, 0}, {30, 1.0, 0}, {14, 2.0, 0.2}, {24, 1.4, 0.3}};
  for (const auto& [speed, width, castTime] : cases) {
    const double safe = sim::safeDistance(speed, width, castTime, 0.5, 5, 0.2);
    double lastHit = 0;
    double firstMiss = base::Infinity;
    for (double d = 2; d <= 16; d += 0.5) {
      if (shotHits(d, speed, width, castTime))
        lastHit = d;
      else
        firstMiss = base::min(firstMiss, d);
    }
    // One clean boundary: every shorter shot hits, every longer one is dodged.
    test::ok(firstMiss > lastHit || firstMiss == base::Infinity,
             base::cat("speed ", speed, ", width ", width, ", wind-up ", castTime, ": hits to ", lastHit, " m, first miss at ", firstMiss, " m"));
    // The simulation gives the target one tick more than the formula (a shot flies from the tick after its
    // launch) and it measures to the target's edge; within a metre and a half the two agree.
    test::ok(base::abs(lastHit - safe) <= 1.5, base::cat("speed ", speed, ", width ", width, ", wind-up ", castTime, ": model says ",
                                                         base::toFixed(safe, 2), " m, the bot is hit up to ", lastHit, " m"));
  }
}

namespace {

struct RunAim {
  base::Opt<double> x = base::none;
  base::Opt<double> y = base::none;
  base::Opt<bool> target = base::none;
};
CL_FIELDS(RunAim, x, y, target);

}  // namespace

CL_TEST("dodger: it leaves a telegraphed circle and a wound-up area if there is time, and is hit by a targeted cast") {
  const auto run = [&](base::Ref<sim::ProgramDef> program, base::Ref<RunAim> aim) {
    const auto s = sim::duel(6);
    const auto target = sim::operative(s, sim::B);
    sim::equip(s, sim::A, {program});
    const auto dodger = dodgeOnly(s, sim::B);
    const base::JsonObject cmd{{"type", "cast"}, {"program", "p"}};
    if (aim->target.orElse(false))
      cmd.set("target", target->alias[0]);
    else {
      cmd.set("x", base::toJson(aim->x));
      cmd.set("y", base::toJson(aim->y));
    }
    sim::submitCommand(s->ctx, s->world, sim::A, cmd);
    double dmg = 0;
    for (double w = 0; w < 40; w++) {
      for (const auto& c : dodger->onWindow(sim::buildPlayerView(s->ctx, s->world, sim::B))) {
        sim::submitCommand(s->ctx, s->world, sim::B, base::toJson(c));
      }
      dmg += sim::totalDamage(sim::runLog(s, s->ctx->windowTicks), target);
    }
    return dmg;
  };
  const base::Json hit = base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}, {"type", "override"}};
  // Radius 2 with 1.5 s of warning: it needs (2 + 0.5) / 5 + 0.2 = 0.7 s. It gets out.
  test::equal(run(sim::active("p", {base::JsonObject{
                                       {"block", "del.circle"}, {"range", 10}, {"radius", 2}, {"delay", 1.5}, {"effects", base::JsonArray{hit}}}}),
                  base::make<RunAim>({.x = 42, .y = 17})),
              0);
  // The same circle with 0.4 s of warning cannot be left.
  test::equal(run(sim::active("p", {base::JsonObject{
                                       {"block", "del.circle"}, {"range", 10}, {"radius", 2}, {"delay", 0.4}, {"effects", base::JsonArray{hit}}}}),
                  base::make<RunAim>({.x = 42, .y = 17})),
              10);
  // A strip 2 m wide wound up for a second: out. Without a wind-up: hit.
  test::equal(run(sim::active("p", {base::JsonObject{{"block", "del.line_area"}, {"range", 9}, {"width", 2}, {"effects", base::JsonArray{hit}}}},
                              {{"castTime", 1}}),
                  base::make<RunAim>({.x = 42, .y = 17})),
              0);
  test::equal(run(sim::active("p", {base::JsonObject{{"block", "del.line_area"}, {"range", 9}, {"width", 2}, {"effects", base::JsonArray{hit}}}}),
                  base::make<RunAim>({.x = 42, .y = 17})),
              10);
  // Nothing helps against a targeted cast, wind-up or not.
  test::equal(
      run(sim::active("p", {base::JsonObject{{"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{hit}}}}, {{"castTime", 1}}),
          base::make<RunAim>({.target = true})),
      10);
}

CL_TEST("dodger: a wind-up it can see is dodged earlier than a shot it only sees in flight") {
  // Wind-up 0.5 s, speed 14, width 1.2: by the model the shot is dodgeable at every distance if the target reads
  // the wind-up, and to 14 x 0.42 = 5.9 m if it only reacts to the shot itself.
  const double withWindup = sim::safeDistance(14, 1.2, 0.5, 0.5, 5, 0.2);
  test::equal(withWindup, 0);
  test::equal(shotHits(4, 14, 1.2, 0.5), false, "it used the wind-up");
  test::equal(shotHits(4, 14, 1.2, 0), true, "without a wind-up the same shot hits at 4 m");
}

CL_TEST("shop: botclient buys and sells through core catalogue steps with bound refunds") {
  const auto s = sim::scene(base::make<sim::SceneOptions>({.waves = false}));
  const auto p = s->world->players[0];
  const auto passive = sim::findStep(s->ctx->pricing, base::make<sim::BuildRequest>({.augments = {}}), "add:splitfire", sim::DEFAULT_CATALOGUE());
  test::ok(passive);
  const auto range = sim::findStep(s->ctx->pricing, passive->build, "stat:attackRange:up", sim::DEFAULT_CATALOGUE());
  test::ok(range);
  const double startingCredits = range->price;
  p->credits = startingCredits;
  const auto init = base::make<BotInit>({.seat = 0,
                                         .team = sim::teamName(p->team),
                                         .slot = p->slot,
                                         .teamSize = s->ctx->teamSize,
                                         .seed = 7,
                                         .tickRate = s->ctx->rules->tickRate,
                                         .windowTicks = s->ctx->windowTicks,
                                         .map = s->ctx->map,
                                         .balance = s->ctx->balance,
                                         .mode = s->ctx->mode,
                                         .pricing = sim::DEFAULT_PRICING(),
                                         .lane = "mid"});
  const auto buyBrain =
      createBrain(init, false, {base::make<StepStep>({.step = "add:splitfire"}), base::make<StepStep>({.step = "stat:attackRange:up"})},
                  base::Array<base::Array<std::string>>{});
  const auto buyCmd = shopCommand(buyBrain, sim::buildPlayerView(s->ctx, s->world, 0));
  test::ok(buyCmd && (*buyCmd).is<sim::CommandCommit>());
  test::ok(sim::submitCommand(s->ctx, s->world, 0, base::toJson(*buyCmd)));
  for (double i = 0; i < s->ctx->windowTicks * 2; i++) sim::step(s->ctx, s->world);
  test::equal(p->build->augments["attackRange"], 1);
  test::ok(p->build->programs.some([](base::Ref<sim::ProgramDef> d) { return d->id == "splitfire"; }));
  const double creditsAfterBuy = p->credits;
  const double priceAfterBuy = p->price;
  test::equal(priceAfterBuy, startingCredits);
  test::ok(creditsAfterBuy >= startingCredits - priceAfterBuy);

  const auto sellBrain =
      createBrain(init, false, {base::make<StepRemove>({.remove = "splitfire"}), base::make<StepStep>({.step = "stat:attackRange:down"})},
                  base::Array<base::Array<std::string>>{});
  const auto sellCmd = shopCommand(sellBrain, sim::buildPlayerView(s->ctx, s->world, 0));
  test::ok(sellCmd && (*sellCmd).is<sim::CommandCommit>() && (*sellCmd).as<sim::CommandCommit>()->quote &&
           (*sellCmd).as<sim::CommandCommit>()->quote->refund.orElse(0) > 0);
  test::ok(sim::submitCommand(s->ctx, s->world, 0, base::toJson(*sellCmd)));
  for (double i = 0; i < s->ctx->windowTicks * 2; i++) sim::step(s->ctx, s->world);
  test::equal(p->build->augments["attackRange"], 0);
  test::equal(p->build->programs.length(), 0);
  test::equal(p->price, 0);
  test::equal(*(*sellCmd).as<sim::CommandCommit>()->quote->refund, priceAfterBuy);
  test::ok(p->credits >= startingCredits, "full refund restored credits");
}

}  // namespace cl::bots
