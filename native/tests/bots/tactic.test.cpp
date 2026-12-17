// The generic tactic: it reads what a Program does from its definition, and plays builds it has never seen:
// control before damage, the dodgeable shot while the target is held, protection when hurt, flight with a dash.
#include "base/test.h"
#include "bots/analyse.h"
#include "bots/api.h"
#include "bots/bots/builder.h"
#include "bots/builds.h"
#include "sim/context.h"
#include "sim/pricing/preview.h"
#include "sim/programs/types.h"
#include "sim/systems/commands.h"
#include "sim/systems/step.h"
#include "sim/view/view.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::bots {

static base::Ref<Play> read(base::Ref<sim::ProgramDef> def);
static base::Ref<Bot> botFor(base::Ref<sim::Scene> s, base::Ref<BuildSpec> spec, double seat);
static void play(base::Ref<sim::Scene> s, base::Array<base::Null<base::Ref<Bot>>> bots, double windows,
                 base::Opt<base::Fn<void(double, sim::Command, double)>> onCommand = base::none);
static base::Ref<BuildSpec> spec(std::string name, base::Array<base::Ref<sim::ProgramDef>> programs, bool dodge = false);

static base::Json time(double seconds) {
  return base::JsonObject{
      {"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", seconds}}}}};
}

static base::Ref<sim::Preview> preview() {
  static thread_local const auto value = sim::createPreview(sim::loadBalance(), sim::DEFAULT_PRICING(), 3);
  return value;
}

static base::Ref<OwnerStats> STATS() {
  static thread_local const auto value = base::make<OwnerStats>({.weaponPower = 50, .compute = 0, .maxIntegrity = 600});
  return value;
}

static base::Ref<Play> read(base::Ref<sim::ProgramDef> def) {
  const auto r = preview()->validate(base::toJson(def));
  test::ok(r->program, r->errors.join(" | "));
  return analyse(*r->program, STATS());
}

static base::Ref<Bot> botFor(base::Ref<sim::Scene> s, base::Ref<BuildSpec> spec, double seat) {
  const auto p = s->world->players[seat];
  return createBuildBot(spec)(base::make<BotInit>({.seat = seat,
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
                                                   .lane = "mid"}));
}

static void play(base::Ref<sim::Scene> s, base::Array<base::Null<base::Ref<Bot>>> bots, double windows,
                 base::Opt<base::Fn<void(double, sim::Command, double)>> onCommand) {
  for (double w = 0; w < windows && s->world->winner == -1; w++) {
    for (double seat = 0; seat < bots.length(); seat++) {
      const auto b = bots[seat];
      if (!b) continue;
      for (const auto& cmd : b->onWindow(sim::buildPlayerView(s->ctx, s->world, seat))) {
        test::ok(sim::isWellFormed(base::toJson(cmd)), base::stringify(cmd));
        test::ok(sim::submitCommand(s->ctx, s->world, seat, base::toJson(cmd)));
        if (onCommand.has()) (*onCommand)(seat, cmd, s->world->tick);
      }
    }
    for (double i = 0; i < s->ctx->windowTicks; i++) sim::step(s->ctx, s->world);
  }
}

static base::Ref<BuildSpec> spec(std::string name, base::Array<base::Ref<sim::ProgramDef>> programs, bool dodge) {
  return base::make<BuildSpec>(
      {.name = name,
       .idea = "test",
       .opening = programs.map([](base::Ref<sim::ProgramDef> program) -> Step { return base::make<StepProgram>({.program = program}); }),
       .kit = {},
       .plans = {{"integrity"}},
       .dodge = dodge,
       .uplink = base::none});
}

static base::Ref<sim::ProgramDef> HOLD() {
  static thread_local const auto value = base::make<sim::ProgramDef>(
      {.id = "hold",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"charges", time(12)},
           {"do", base::JsonArray{base::JsonObject{{"block", "del.target_enemy"},
                                                   {"range", 9},
                                                   {"affects", base::JsonArray{"operative"}},
                                                   {"effects", base::JsonArray{base::JsonObject{{"block", "cc.root"}, {"seconds", 1.5}}}}}}}}});
  return value;
}

static base::Ref<sim::ProgramDef> BOLT() {
  static thread_local const auto value = base::make<sim::ProgramDef>(
      {.id = "bolt",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"castTime", 0.3},
           {"charges", time(6)},
           {"do", base::JsonArray{base::JsonObject{{"block", "del.line"},
                                                   {"range", 14},
                                                   {"width", 1},
                                                   {"speed", 12},
                                                   {"affects", base::JsonArray{"operative"}},
                                                   {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 90}}}}}}}}});
  return value;
}

static base::Ref<sim::ProgramDef> WARD() {
  static thread_local const auto value = base::make<sim::ProgramDef>(
      {.id = "ward",
       .root = base::JsonObject{{"block", "act.active"},
                                {"charges", time(10)},
                                {"do", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 120}, {"seconds", 4}}}}}});
  return value;
}

static base::Ref<sim::ProgramDef> HOP() {
  static thread_local const auto value = base::make<sim::ProgramDef>(
      {.id = "hop",
       .root = base::JsonObject{
           {"block", "act.active"}, {"charges", time(10)}, {"do", base::JsonArray{base::JsonObject{{"block", "mob.dash"}, {"distance", 7}}}}}});
  return value;
}

CL_TEST("tactic: a definition is read for aim, shape, reach and what it does") {
  const auto lock = read(**BUILDS()["burst"]
                               ->opening
                               .map([](Step s) -> base::Null<base::Ref<sim::ProgramDef>> {
                                 if (const auto program = s.tryAs<StepProgram>()) return program->program;
                                 if (const auto replace = s.tryAs<StepReplace>()) return replace->program;
                                 return base::none;
                               })
                               .find([](base::Null<base::Ref<sim::ProgramDef>> p) { return p && p->id == "lock"; }));
  test::deepEqual(
      base::JsonArray{base::str(lock->aim), base::str(lock->shape), lock->castRange, lock->stun, lock->damage, lock->bandwidth, lock->hostile},
      base::JsonArray{"enemy", "target", 8, 0.8, 10, 90, true});
  const auto bolt = read(BOLT());
  test::deepEqual(
      base::JsonArray{base::str(bolt->aim), base::str(bolt->shape), bolt->reach, bolt->speed, bolt->width, bolt->windup, bolt->damage, bolt->multi},
      base::JsonArray{"point", "line", 14, 12, 1, 0.3, 90, false});
  const auto mire = read(**BUILDS()["zone"]
                               ->opening
                               .map([](Step step) -> base::Null<base::Ref<sim::ProgramDef>> {
                                 if (const auto program = step.tryAs<StepProgram>()) return program->program;
                                 if (const auto replace = step.tryAs<StepReplace>()) return replace->program;
                                 return base::none;
                               })
                               .find([](base::Null<base::Ref<sim::ProgramDef>> p) { return p && p->id == "mire"; }));
  test::deepEqual(base::JsonArray{base::str(mire->shape), mire->radius, mire->delay, mire->multi, mire->affects.includes("drone")},
                  base::JsonArray{"circle", 2.6, 0.4, true, true});
  test::ok(mire->damage > 0 && mire->slow > 0);
  const auto ward = read(WARD());
  test::deepEqual(base::JsonArray{base::str(ward->aim), ward->hostile, ward->shield, base::str(ward->shape)},
                  base::JsonArray{"none", false, 120, "none"});
  const auto hop = read(HOP());
  test::deepEqual(base::JsonArray{base::str(hop->move), hop->moveDistance, hop->groundMobility, hop->blink}, base::JsonArray{"aim", 7, true, false});
  const auto finish = read(base::make<sim::ProgramDef>(
      {.id = "f",
       .root = base::JsonObject{{"block", "act.active"},
                                {"charges", time(9)},
                                {"do", base::JsonArray{base::JsonObject{
                                           {"block", "del.target_enemy"},
                                           {"range", 6},
                                           {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.execute"}, {"threshold", 0.2}}}}}}}}}));
  test::equal(finish->needsLow, 0.2);
  const auto sting = read(base::make<sim::ProgramDef>(
      {.id = "s",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                        {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}}}}}}}}));
  test::equal(sting->kind, PlayKind::passive);
  // A chosen drawback is no reason to cast: the self-slow does not make the Program hostile to anyone.
  const auto burden = read(base::make<sim::ProgramDef>(
      {.id = "b",
       .root = base::JsonObject{{"block", "act.active"},
                                {"charges", time(9)},
                                {"do", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 100}},
                                                       base::JsonObject{{"block", "del.self"},
                                                                        {"effects", base::JsonArray{base::JsonObject{
                                                                                        {"block", "cc.slow"}, {"pct", 0.5}, {"seconds", 2}}}}}}}}}));
  test::deepEqual(base::JsonArray{burden->hostile, burden->heal, burden->slow}, base::JsonArray{false, 100, 0});
}

namespace {
struct Casts {
  std::string program;
  double tick;
};
CL_FIELDS(Casts, program, tick);
}  // namespace

CL_TEST("tactic: control comes first, and the shot that could be dodged follows while the target is held") {
  const auto s = sim::scene(base::make<sim::SceneOptions>({.waves = false}));
  // The target dodges whatever it can: alone, the slow bolt from eleven metres never lands on it.
  const base::Array<base::Null<base::Ref<Bot>>> bots = {botFor(s, spec("combo", {BOLT(), HOLD()}), 0), base::none,
                                                        botFor(s, spec("dummy", {}, true), 2), base::none};
  for (const auto& seat : base::Array<double>{0, 2}) s->world->players[seat]->credits = 6000;
  play(s, bots, 12);
  test::deepEqual(s->world->players[0]->build->programs.map([](base::Ref<sim::ProgramDef> p) { return p->id; }),
                  base::Array<std::string>{"bolt", "hold"});
  sim::place(s, sim::operative(s, 0), 34, 17);
  sim::place(s, sim::operative(s, 2), 42, 17);
  sim::recharge(s, 0);
  const base::Array<base::Ref<Casts>> casts;
  const double before = sim::operative(s, 2)->hp;
  play(s, bots, 40, [&](double seat, sim::Command cmd, double tick) {
    if (seat == 0 && cmd.is<sim::CommandCast>()) casts.push(base::make<Casts>({.program = cmd.as<sim::CommandCast>()->program, .tick = tick}));
  });
  test::ok(casts.length() >= 2, base::stringify(casts));
  test::equal(casts[0]->program, "hold", "the root opens");
  test::equal(casts[1]->program, "bolt", "the bolt follows");
  test::ok(casts[1]->tick - casts[0]->tick <= 2 * s->ctx->windowTicks, "within two windows, while the root lasts");
  test::ok(before - sim::operative(s, 2)->hp >= 60, "and it lands");
}

CL_TEST("tactic: a hurt bot shields itself, and one that flees uses its dash toward home") {
  const auto s = sim::scene(base::make<sim::SceneOptions>({.waves = false}));
  const base::Array<base::Null<base::Ref<Bot>>> bots = {botFor(s, spec("safe", {WARD(), HOP()}), 0), base::none, botFor(s, spec("plain", {}), 2),
                                                        base::none};
  for (const auto& seat : base::Array<double>{0, 2}) s->world->players[seat]->credits = 6000;
  play(s, bots, 12);
  const auto me = sim::operative(s, 0);
  sim::place(s, me, 38, 17);
  sim::place(s, sim::operative(s, 2), 43, 17);
  sim::recharge(s, 0);
  me->hp = me->maxHp * 0.5;
  const base::Array<std::string> used;
  play(s, bots, 6, [&](double seat, sim::Command cmd, double) {
    if (seat == 0 && cmd.is<sim::CommandCast>()) used.push(cmd.as<sim::CommandCast>()->program);
  });
  test::ok(used.includes("ward"), base::cat("shield when hurt and under fire: ", used.join(", ")));
  me->hp = me->maxHp * 0.12;
  const double x = me->x;
  play(s, bots, 6, [&](double seat, sim::Command cmd, double) {
    if (seat == 0 && cmd.is<sim::CommandCast>()) used.push(cmd.as<sim::CommandCast>()->program);
  });
  test::ok(used.includes("hop"), base::cat("dash when leaving: ", used.join(", ")));
  test::ok(me->x < x - 5, "toward its own base");
}

CL_TEST("tactic: resources and charges are respected: nothing is cast that cannot be paid") {
  const auto s = sim::scene(base::make<sim::SceneOptions>({.waves = false}));
  const auto dear = base::make<sim::ProgramDef>(
      {.id = "dear",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"charges", time(2)},
           {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 200}}},
           {"do", base::JsonArray{base::JsonObject{{"block", "del.target_enemy"},
                                                   {"range", 9},
                                                   {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}}}}}}}}});
  const base::Array<base::Null<base::Ref<Bot>>> bots = {botFor(s, spec("dear", {dear}), 0), base::none, botFor(s, spec("plain", {}), 2), base::none};
  for (const auto& seat : base::Array<double>{0, 2}) s->world->players[seat]->credits = 6000;
  play(s, bots, 12);
  sim::place(s, sim::operative(s, 0), 36, 17);
  sim::place(s, sim::operative(s, 2), 42, 17);
  sim::recharge(s, 0);
  double casts = 0;
  play(s, bots, 80, [&](double seat, sim::Command cmd, double) {
    if (seat == 0 && cmd.is<sim::CommandCast>()) casts++;
  });
  const auto refused = s->world->seatEvents[0].filter([](sim::ViewEvent ev) { return ev.is<sim::ViewEventRejected>(); });
  // 300 Bandwidth and 3 per second: one cast at once, a second after about 33 seconds; eight seconds allow one.
  test::equal(casts, 1);
  test::deepEqual(refused, base::Array<sim::ViewEvent>{});
}

CL_TEST("dodging: a build bot decides whether leaving is worth it; a weak zone is no reason to give up its place") {
  const auto zone = [](double amount, base::JsonArray extra = {}) {
    return base::make<sim::ProgramDef>(
        {.id = "zone",
         .root = base::JsonObject{
             {"block", "act.active"},
             {"charges", time(5)},
             {"do",
              base::JsonArray{base::JsonObject{
                  {"block", "del.circle"},
                  {"range", 12},
                  {"radius", 3},
                  {"atPoint", base::JsonArray{base::JsonObject{
                                  {"block", "wld.zone"},
                                  {"radius", 3},
                                  {"seconds", 4},
                                  {"interval", 0.5},
                                  {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", amount}}}.concat(extra)}}}}}}}}});
  };
  const auto left = [&](base::Ref<sim::ProgramDef> program) {
    const auto s = sim::scene(base::make<sim::SceneOptions>({.waves = false}));
    const auto dodger = botFor(s, spec("steady", {}, true), 0);
    sim::place(s, sim::operative(s, 0), 34, 17);
    sim::place(s, sim::operative(s, 2), 42, 17);
    sim::equip(s, 2, {program});
    sim::cast(s, 2, "zone", base::make<sim::CastOptions>({.x = 34, .y = 17}), 1);
    bool moved = false;
    play(s, {dodger}, 6, [&](double, sim::Command cmd, double) {
      if (const auto move = cmd.tryAs<sim::CommandMove>()) {
        if (base::abs(move->x - 34) + base::abs(move->y - 17) > 2 && move->x < 40) moved = true;
      }
    });
    return moved;
  };
  test::equal(left(zone(4)), false, "twelve points over the next pulses: it stays");
  test::equal(left(zone(40)), true, "a fifth of its Integrity: it leaves");
}

}  // namespace cl::bots
