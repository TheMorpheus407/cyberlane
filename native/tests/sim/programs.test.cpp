// Programs as a whole: validation, the runtime's guarantees (captured definitions, fixed order, values read at
// resolution, finite repetition) and the lineage of damage.
#include "tests/sim/programs.h"
#include "base/test.h"
#include "sim/programs/lineage.h"
#include "sim/programs/registry.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "sim/programs/types.h"
#include "sim/programs/validate.h"
#include "sim/systems/commands.h"
#include "sim/systems/hashState.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

static base::Ref<Scene> mortarScene();

static base::Json LINE() {
  static thread_local const base::Json value =
      base::JsonObject{{"block", "del.line"}, {"range", 12}, {"width", 1}, {"speed", 30}, {"onHit", base::JsonArray{HIT_50()}}};
  return value;
}

// ---- validation -------------------------------------------------------------------------------------------------

CL_TEST("validate: a well-formed Program compiles, with defaults filled in and a normalised definition that validates again") {
  const auto p = compiled(base::toJson(active("needle", {LINE()})));
  test::equal(p->kind, ProgramKind::active);
  test::equal(p->maxCharges, 1);
  test::deepEqual(p->aims.map([&](base::Ref<CastAim> a) { return a->kind; }), base::Array<AimKind>{AimKind::point});
  const auto line = p->nodes.find([&](base::Ref<CNode> n) { return n->block == "del.line"; });
  test::ok(line);
  test::deepEqual(base::JsonArray{line->p.get("side").orElse(base::Json{}), line->p.get("affects").orElse(base::Json{})},
                  base::JsonArray{"enemy", base::JsonArray{"operative", "drone", "neutral"}}, "defaults");
  test::deepEqual(line->chain, base::Array<std::string>{"act.active", "del.line"});
  // The normalised definition is what views publish; buying it back must give the same Program.
  const auto again = compiled(base::toJson(base::deepClone(p->def)));
  test::equal(again->key, p->key);
  test::equal(again->keyHash, p->keyHash);
  test::frozen("definitions cannot be changed after they were checked");
}

CL_TEST("validate: what cannot be executed is rejected, and the reason names the place and the fix") {
  const base::Array<std::tuple<std::string, base::Json, std::string>> cases{
    {"unknown block", base::toJson(active("x", base::JsonArray{base::JsonObject{{"block", "del.laser"}, {"range", 5}}})), R"re(root\.do\[0\]: unknown block "del\.laser")re"},
    {"missing parameter", base::toJson(active("x", base::JsonArray{base::JsonObject{{"block", "del.line"}, {"width", 1}, {"speed", 30}, {"onHit", base::JsonArray{HIT_50()}}}})), R"re(root\.do\[0\] \(del\.line\): parameter "range" is missing \(a number between 1 and 300 m\))re"},
    {"out of its domain", base::toJson(active("x", base::JsonArray{[&] { const auto copy = LINE().asObject().clone(); copy.set("speed", 500); return copy; }()})), R"re("speed" must be a number between 5 and 80 m/s, got 500)re"},
    {"wrong type", base::toJson(active("x", base::JsonArray{[&] { const auto copy = LINE().asObject().clone(); copy.set("width", "wide"); return copy; }()})), R"re("width" must be a number between 0\.2 and 6 m, got "wide")re"},
    {"not a number", base::toJson(active("x", base::JsonArray{[&] { const auto copy = LINE().asObject().clone(); copy.set("range", nullptr); return copy; }()})), R"re("range" must be)re"},
    {"unknown parameter", base::toJson(active("x", base::JsonArray{[&] { const auto copy = LINE().asObject().clone(); copy.set("colour", "red"); return copy; }()})), R"re(unknown parameter "colour" \(this block has: range, width, speed)re"},
    {"illegal enum", base::toJson(targeted("x", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 5}, {"type", "fire"}}})), R"re("type" must be one of tech, kinetic, override, got "fire")re"},
    {"illegal class", base::toJson(active("x", base::JsonArray{[&] { const auto copy = LINE().asObject().clone(); copy.set("affects", base::JsonArray{"operative", "tree"}); return copy; }()})), R"re("affects" must be a list with one or more of operative, drone, neutral, structure)re"},
    {"not whole", base::toJson(active("x", base::JsonArray{base::JsonObject{{"block", "del.cone"}, {"range", 5}, {"angle", 45.5}, {"effects", base::JsonArray{HIT_50()}}}})), R"re("angle" must be a whole number between 10 and 180 degrees)re"},
    {"block in the wrong place", base::toJson(active("x", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 5}}})), R"re(a source block cannot stand here; this place takes delivery or action or effect or condition blocks)re"},
    {"effect without a unit", base::toJson(active("x", base::JsonArray{HIT_50()})), R"re(this effect needs a unit to land on; put it inside a delivery)re"},
    {"no charges", base::JsonObject{{"id", "x"}, {"root", base::JsonObject{{"block", "act.active"}, {"do", base::JsonArray{LINE()}}}}}, R"re("charges" is missing)re"},
    {"empty sources", base::JsonObject{{"id", "x"}, {"root", base::JsonObject{{"block", "act.active"}, {"charges", base::JsonObject{{"block", "act.charges"}, {"sources", base::JsonArray{}}}}, {"do", base::JsonArray{LINE()}}}}}, R"re("sources" must not be empty)re"},
    {"a list where one block belongs", base::JsonObject{{"id", "x"}, {"root", base::JsonObject{{"block", "act.active"}, {"charges", base::JsonArray{QUICK()}}, {"do", base::JsonArray{LINE()}}}}}, R"re(root\.charges: expected a block)re"},
    {"root is not an activation", base::JsonObject{{"id", "x"}, {"root", LINE()}}, R"re(a delivery block cannot stand here; this place takes root blocks)re"},
    {"bad id", base::JsonObject{{"id", "Needle Shot"}, {"root", base::JsonObject{}}}, R"re(id must be 1 to 32 lower-case letters)re"},
    {"bad proc", [&] { const auto copy = base::toJson(active("x", {LINE()})).asObject(); copy.set("proc", 1.5); return copy; }(), R"re(proc must be a number between 0 and 1, got 1\.5)re"},
    {"unknown field", [&] { const auto copy = base::toJson(active("x", {LINE()})).asObject(); copy.set("price", 0); return copy; }(), R"re(unknown field "price")re"},
    {"two units in one cast", base::toJson(active("x", base::JsonArray{base::JsonObject{{"block", "del.target_enemy"}, {"range", 5}, {"effects", base::JsonArray{HIT_50()}}}, base::JsonObject{{"block", "del.target_ally"}, {"range", 5}, {"effects", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 5}}}}}})), R"re(asks for an enemy \(del\.target_enemy\) and for an ally)re"},
    {"bad amount", base::toJson(targeted("x", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 10}, {"luck", 2}}}}})), R"re("amount" must be a number up to 5000, or an object with any of flat, weaponPower)re"},
    {"not an object", "needle", R"re(a Program must be an object)re"},
  };
  for (const auto& [what, def, pattern] : cases) {
    const auto errors = errorsOf(def);
    test::ok(errors.length() > 0, what + ": rejected");
    test::match(errors.join("\n"), pattern, what);
  }
}

CL_TEST("validate: every reason is reported at once, not only the first") {
  const auto errors = errorsOf(base::toJson(
      active("x", base::JsonArray{base::JsonObject{{"block", "del.line"},
                                                   {"range", 0},
                                                   {"width", 99},
                                                   {"speed", 30},
                                                   {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", -1}}}}}})));
  test::equal(errors.length(), 3, errors.join(" | "));
}

CL_TEST("validate: repetition is finite and bounded before anything is bought") {
  // del.delay repeats a fixed number of times; the count has a domain.
  test::match(errorsOf(base::toJson(active("x", base::JsonArray{base::JsonObject{
                                                    {"block", "del.delay"},
                                                    {"seconds", 1},
                                                    {"repeat", 1000},
                                                    {"then", base::JsonArray{base::JsonObject{
                                                                 {"block", "del.nova"}, {"radius", 2}, {"effects", base::JsonArray{HIT_50()}}}}}}})))
                  .join("\n"),
              R"("repeat" must be a whole number between 0 and 20)");
  // Nested repetition multiplies; beyond the server's limit the Program is refused with the number and a way out.
  const base::Json nova = base::JsonObject{{"block", "del.nova"}, {"radius", 2}, {"effects", base::JsonArray{HIT_50()}}};
  base::Json node = nova;
  for (double i = 0; i < 4; i++) node = base::JsonObject{{"block", "del.delay"}, {"seconds", 0.1}, {"repeat", 20}, {"then", base::JsonArray{node}}};
  const auto errors = errorsOf(base::toJson(active("x", {node}))).join("\n");
  test::match(errors, R"(one activation can set off up to \d+ effect resolutions; the server's limit is 20000\. Lower a repeat count)");
  // The same nesting with small counts is fine: there is no arbitrary depth limit.
  node = nova;
  for (double i = 0; i < 4; i++) node = base::JsonObject{{"block", "del.delay"}, {"seconds", 0.1}, {"repeat", 2}, {"then", base::JsonArray{node}}};
  test::deepEqual(errorsOf(base::toJson(active("x", {node}))), base::Array<std::string>{});
  const auto s = scene();
  const base::Json big = base::JsonObject{
      {"id", "x"}, {"root", base::JsonObject{{"block", "act.active"}, {"charges", QUICK()}, {"do", base::JsonArray::filled(200, LINE())}}}};
  test::match(compileProgram(big, BLOCKS(), s->ctx->rules->programs)->errors.join("\n"), "more than 120 blocks");
}

CL_TEST("validate: a build is checked as a whole: unique ids, and trigger cycles need a finite chain count") {
  const auto s = scene();
  const auto settings = s->ctx->rules->programs;
  const auto daemon = [&](std::string id, double proc, base::Opt<double> chain = base::none) {
    const base::JsonObject trigger{{"block", "trg.on_attack_hit"}};
    if (chain.has()) trigger.set("chain", *chain);
    trigger.set("effects", base::JsonArray{HIT_50()});
    return compiled(base::JsonObject{{"id", id}, {"proc", proc}, {"root", base::JsonObject{{"block", "act.passive"}, {"trigger", trigger}}}});
  };
  test::match(checkBuild({compiled(base::toJson(active("a", {LINE()}))), compiled(base::toJson(active("a", {LINE()})))}, settings).join("\n"),
              R"(two Programs share the id "a")");
  test::deepEqual(checkBuild({daemon("d", 0)}, settings), base::Array<std::string>{}, "a Daemon whose hits trigger nothing is not a cycle");
  test::match(checkBuild({daemon("d", 0.5)}, settings).join("\n"),
              R"(Program "d": its hits trigger on-hit Daemons \(proc 0\.5\) and it is an on-hit Daemon itself)");
  test::deepEqual(checkBuild({daemon("d", 0.5, 0)}, settings), base::Array<std::string>{}, "chain 0 is a finite count");
  // A cycle through two Daemons: each needs its own count.
  const auto two = checkBuild({daemon("d1", 1), daemon("d2", 1, 1)}, settings);
  test::equal(two.length(), 1);
  test::match(two[0], R"(Program "d1")");
  const base::Array<base::Ref<CompiledProgram>> many;
  for (double i = 0; i < 25; i++) many.push(compiled(base::toJson(active(base::cat("p", i), {LINE()}))));
  test::match(checkBuild(many, settings).join("\n"), "at most 24 Programs on this server; this one has 25");
}

// ---- runtime ----------------------------------------------------------------------------------------------------

CL_TEST("runtime: a cast captures its definition; rebuilding or selling the Program does not change what is under way") {
  const auto s = duel(10);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto shot = [&](double amount) {
    return active("shot", base::JsonArray{base::JsonObject{
                              {"block", "del.line"},
                              {"range", 14},
                              {"width", 1},
                              {"speed", 15},
                              {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", amount}, {"type", "override"}}}}}});
  };
  equip(s, A, {shot(50)});
  cast(s, A, "shot", base::make<CastOptions>({.x = 60, .y = 17}));
  // The shot is in flight. The owner goes home and rebuilds the Program into a stronger one, then sells it.
  place(s, a, 6, 18);
  equip(s, A, {shot(500)});
  equip(s, A, {});
  place(s, a, 36, 17);
  test::equal(totalDamage(runLog(s, 40), b), 50, "the shot does what it was cast to do");
}

CL_TEST("runtime: repetition counters are fixed when the timer is set and run out exactly, also without their Program") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto waves = active(
      "waves", base::JsonArray{base::JsonObject{
                   {"block", "del.delay"},
                   {"seconds", 0.5},
                   {"repeat", 4},
                   {"interval", 0.5},
                   {"then", base::JsonArray{base::JsonObject{
                                {"block", "del.nova"},
                                {"radius", 8},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}, {"type", "override"}}}}}}}}});
  equip(s, A, {waves});
  cast(s, A, "waves");
  place(s, a, 6, 18);
  equip(s, A, {});
  place(s, a, 36, 17);
  // The area is centred where the timer was set, not where the owner stands now.
  place(s, a, 20, 20);
  test::equal(totalDamage(runLog(s, 200), b), 40, "four repetitions, no more, no fewer");
}

CL_TEST("runtime: effects resolve in a fixed order: seat by seat, and within a Program in the order of the definition") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  // Both shield themselves and hit each other in the same window. Order within one Program: shield first.
  const auto trade = [&](std::string id) {
    return active(
        id, base::JsonArray{
                base::JsonObject{{"block", "def.shield"}, {"amount", 30}, {"seconds", 2}},
                base::JsonObject{{"block", "del.target_enemy"},
                                 {"range", 10},
                                 {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}}}}});
  };

  equip(s, A, {trade("ta")});
  equip(s, B, {trade("tb")});
  for (const auto& e : base::Array<base::Ref<Entity>>{a, b}) {
    e->baseRegen = 0;
    e->regen = 0;
  }
  // Seat 2 submits first; the commands are still applied in seat order.
  submitCommand(s->ctx, s->world, B, base::JsonObject{{"type", "cast"}, {"program", "tb"}, {"target", a->alias[1]}});
  submitCommand(s->ctx, s->world, A, base::JsonObject{{"type", "cast"}, {"program", "ta"}, {"target", b->alias[0]}});
  const auto log = runLog(s, 4);
  // Shields are in place before any damage of the tick is applied, whoever cast first.
  test::deepEqual(base::Array<double>{a->hp, b->hp}, base::Array<double>{530, 530});
  const auto casts = log.filter([&](SimEvent e) { return e.is<SimEventCast>(); }).map([&](SimEvent e) {
    return e.is<SimEventCast>() ? e.as<SimEventCast>()->seat : -1;
  });
  test::deepEqual(casts, base::Array<double>{A, B});
}

CL_TEST("runtime: Programs are deterministic: the same commands give the same hashes, and a replay reproduces them") {
  const base::Array<base::Array<base::Ref<CommandEnvelope>>> record;
  const auto play = [&](base::Null<base::Array<base::Array<base::Ref<CommandEnvelope>>>> replay) {
    const auto s = duel(7, base::make<SceneOptions>({.waves = true, .armedStructures = true}));
    const base::Array<base::Ref<ProgramDef>> kit{
        active("shot", base::JsonArray{base::JsonObject{
                           {"block", "del.line"},
                           {"range", 14},
                           {"width", 1.2},
                           {"speed", 20},
                           {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 3}}},
                           {"onHit", base::JsonArray{HIT_50(), base::JsonObject{{"block", "cc.slow"}, {"pct", 0.3}, {"seconds", 1}}}}}}),
        active("pool", base::JsonArray{base::JsonObject{
                           {"block", "del.circle"},
                           {"range", 10},
                           {"radius", 2},
                           {"delay", 0.5},
                           {"atPoint", base::JsonArray{base::JsonObject{
                                           {"block", "wld.zone"},
                                           {"radius", 3},
                                           {"seconds", 3},
                                           {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.dot"}, {"amount", 20}, {"seconds", 1}}}}}}}}}),
        base::make<ProgramDef>(
            {.id = "spark",
             .proc = 0.5,
             .root =
                 base::JsonObject{
                     {"block", "act.passive"},
                     {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                                  {"chain", 1},
                                                  {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 9}},
                                                                              base::JsonObject{{"block", "cc.knockback"}, {"distance", 1}}}}}}}}),
        active("dash", base::JsonArray{base::JsonObject{{"block", "mob.dash"}, {"distance", 5}},
                                       base::JsonObject{{"block", "def.shield"}, {"amount", 80}, {"seconds", 2}}}),
    };
    equip(s, A, kit);
    equip(s, B, kit);
    const base::Array<std::string> hashes;
    for (double w = 0; w < 500; w++) {
      hashes.push(hashWorld(s->world));
      const base::Array<base::Ref<CommandEnvelope>> envelopes;
      if (replay) {
        for (const auto& env : (*replay)[w]) resubmitEnvelope(s->ctx, s->world, env);
      } else {
        for (const auto& seat : base::Array<double>{A, B}) {
          const auto me = operative(s, seat);
          const auto foe = operative(s, seat == A ? B : A);
          const double k = base::mod(w * 7 + seat * 3, 23);
          const base::JsonArray cmds;
          if (k == 0) cmds.push(base::JsonObject{{"type", "cast"}, {"program", "shot"}, {"x", foe->x}, {"y", foe->y}});
          if (k == 5) cmds.push(base::JsonObject{{"type", "cast"}, {"program", "pool"}, {"x", foe->x}, {"y", foe->y}});
          if (k == 9) cmds.push(base::JsonObject{{"type", "attack"}, {"target", foe->alias[s->world->players[seat]->team]}});
          if (k == 14) cmds.push(base::JsonObject{{"type", "cast"}, {"program", "dash"}, {"x", me->x + (seat == A ? 3 : -3)}, {"y", me->y + 1}});
          if (k == 18) cmds.push(base::JsonObject{{"type", "move"}, {"x", 36 + base::mod(w * 5, 12)}, {"y", 15 + base::mod(w, 9)}});
          for (const auto& cmd : cmds) {
            const auto env = submitCommand(s->ctx, s->world, seat, cmd);
            if (env) envelopes.push(*env);
          }
        }
        record.push(base::deepClone(envelopes));
      }
      for (double i = 0; i < s->ctx->windowTicks; i++) step(s->ctx, s->world);
    }
    hashes.push(hashWorld(s->world));
    return hashes;
  };
  const auto first = play(base::none);
  const auto second = play(record);
  test::deepEqual(second, first);
  test::ok(base::Set<std::string>::from(first).size() > 480, "and the state changes from window to window");
}

// ---- lineage ----------------------------------------------------------------------------------------------------

/** A shot that leaves a zone where it hits, which puts damage over time on whoever stands in it. */
static base::Ref<ProgramDef> MORTAR() {
  static thread_local const auto value = active(
      "mortar",
      base::JsonArray{base::JsonObject{
          {"block", "del.line"},
          {"range", 14},
          {"width", 1},
          {"speed", 20},
          {"onHit", base::JsonArray{base::JsonObject{
                        {"block", "wld.zone"},
                        {"radius", 2.5},
                        {"seconds", 3},
                        {"interval", 0.5},
                        {"effects", base::JsonArray{base::JsonObject{
                                        {"block", "dmg.dot"}, {"amount", 300}, {"seconds", 1}, {"interval", 0.25}, {"type", "override"}}}}}}}}});
  return value;
}

static base::Ref<Scene> mortarScene() {
  const auto s = duel(8);
  equip(s, A, {MORTAR()});
  const auto b = operative(s, B);
  b->baseSpeed = 0;
  b->speed = 0;
  return s;
}

CL_TEST("lineage: damage from a shot that made a zone that set a damage over time names owner, Program and the chain of blocks") {
  const auto s = mortarScene();
  const auto b = operative(s, B);
  const auto log = cast(s, A, "mortar", base::make<CastOptions>({.x = 60, .y = 17}), 40)->log;
  const auto hits = damageTo(log, b);
  test::ok(hits.length() >= 3);
  for (const auto& h : hits) {
    const auto l = lineageOf(h->instance);
    test::ok(l);
    test::deepEqual(base::JsonArray{l->seat, l->programId, base::str(l->kind)}, base::JsonArray{A, "mortar", "program"});
    test::deepEqual(l->chain, base::Array<std::string>{"act.active", "del.line", "wld.zone", "dmg.dot"});
    test::equal(l->path, "root.do[0].onHit[0].effects[0]");
    test::equal(h->instance->sourceKind, SourceKind::dot);
    test::equal(h->instance->attackerSeat, A);
  }
  test::equal(base::Set<std::string>::from(hits.map([&](base::Ref<DamageToResult> h) -> std::string {
                const auto l = lineageOf(h->instance);
                return l ? base::str(l->activationId) : "undefined";
              })).size(),
              1, "all of it goes back to the one cast");
  const auto instance = base::make<DamageInstance>(*hits[0]->instance);
  instance->exec = base::Null<base::Ref<Exec>>{};
  test::equal(lineageOf(instance), base::none, "damage without an execution has no lineage");
}

CL_TEST("lineage: the chain survives its owner's death and its Program's sale, and the kill is still credited") {
  const auto s = mortarScene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto p = s->world->players[A];
  cast(s, A, "mortar", base::make<CastOptions>({.x = 60, .y = 17}), 3);
  // The shot is in the air. Its owner dies, and while dead sells the Program.
  hit(s, a, 9999, operative(s, 3));
  run(s, 1);
  test::equal(a->alive, false);
  const auto q = commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{}}});
  test::ok(q->ok, "a dead Operative may shop");
  test::equal(p->programs.length(), 0);
  b->hp = 200;
  const auto log = runLog(s, 60);
  test::deepEqual(base::Set<std::string>::from(chains(log, b)).values().toArray(),
                  base::Array<std::string>{"act.active > del.line > wld.zone > dmg.dot"});
  test::equal(b->alive, false, "the zone's damage over time killed");
  test::equal(p->kills, 1, "and the dead owner, who no longer has the Program, is credited");
  const auto kill = log.find([&](SimEvent e) { return e.is<SimEventKill>(); });
  test::ok(kill.has() && (*kill).is<SimEventKill>() && (*kill).as<SimEventKill>()->killerSeat == A &&
           (*kill).as<SimEventKill>()->source == SourceKind::dot);
}

CL_TEST("lineage: basic attacks and on-hit Daemons are told apart") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A,
        {base::make<ProgramDef>(
            {.id = "spark",
             .root = base::JsonObject{
                 {"block", "act.passive"},
                 {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                              {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 5}}}}}}}})});
  hit(s, b, 10, a);
  const auto log = damageTo(runLog(s, 3), b);
  test::equal(log.length(), 1);
  const auto l = lineageOf(log[0]->instance);
  test::ok(l);
  test::deepEqual(base::Array<std::string>{base::str(l->kind), l->chain.join(" > ")},
                  base::Array<std::string>{"daemon", "act.passive > trg.on_attack_hit > dmg.direct"});
  recharge(s, A);
}

}  // namespace cl::sim
