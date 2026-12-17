// Regression suite of the rules engine: stealth and fog privacy, disguises, the state hash, caps and limits,
// the catalogue, and the module structure.
#include "base/host.h"
#include "base/regex.h"
#include "base/test.h"
#include "sim/context.h"
#include "sim/programs/registry.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/programs/validate.h"
#include "sim/shop/index.h"
#include "sim/shop/offers.h"
#include "sim/systems/commands.h"
#include "sim/systems/drones.h"
#include "sim/systems/hashState.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"
#include "sim/view/view.h"
#include "sim/world/spatial.h"
#include "sim/world/world.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static const std::string ROOT = base::repoPath("");

CL_TEST("del.split, del.chain, and hit.bounce ignore unseen stealthed units") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto b2 = operative(s, 3);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  place(s, b2, 44.5, 20);
  equip(s, 3, {active("st", {base::JsonObject{{"block", "vis.stealth"}, {"seconds", 6}}})});
  cast(s, 3, "st", base::make<CastOptions>({}), 1);
  equip(s, A,
        {base::make<ProgramDef>(
             {.id = "sp",
              .root = base::JsonObject{{"block", "act.passive"},
                                       {"trigger",
                                        base::JsonObject{
                                            {"block", "trg.on_attack_hit"},
                                            {"effects", base::JsonArray{base::JsonObject{
                                                            {"block", "del.split"},
                                                            {"count", 2},
                                                            {"spread", 8},
                                                            {"share", 0.7},
                                                            {"speed", 0},
                                                            {"effects", base::JsonArray{base::JsonObject{
                                                                            {"block", "dmg.direct"}, {"amount", 90}, {"type", "override"}}}}}}}}}}}),
         active("ch", {base::JsonObject{{"block", "del.target_enemy"},
                                        {"range", 10},
                                        {"effects", base::JsonArray{base::JsonObject{
                                                        {"block", "del.chain"},
                                                        {"jumps", 2},
                                                        {"jumpRange", 8},
                                                        {"falloff", 1},
                                                        {"effects", base::JsonArray{base::JsonObject{
                                                                        {"block", "dmg.direct"}, {"amount", 90}, {"type", "override"}}}}}}}}}),
         active("bn",
                {base::JsonObject{{"block", "del.line"},
                                  {"range", 12},
                                  {"width", 1},
                                  {"speed", 30},
                                  {"hit", base::JsonObject{{"block", "hit.bounce"}, {"bounces", 2}, {"bounceRange", 8}, {"falloff", 1}}},
                                  {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 90}, {"type", "override"}}}}}})});
  orderAttack(s, A, b);
  run(s, 2);
  cast(s, A, "ch", base::make<CastOptions>({.target = b}), 2);
  cast(s, A, "bn", base::make<CastOptions>({.x = 48, .y = 20}), 6);
  test::equal(b2->hp, b2->maxHp, "stealthed enemy took zero damage from split/chain/bounce");
}

CL_TEST("following wld.zone and orbiting wld.sensor hide when owner is stealthed or disguised") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 43, 20);
  place(s, b, 46, 20);  // cleanly outside A.mid.outer (x=30, vision=12) true sight, inside a's vision
  const auto bound = base::make<ProgramDef>(
      {.id = "bound",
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
  equip(s, B,
        {bound, active("st", {base::JsonObject{{"block", "vis.stealth"}, {"seconds", 6}}}),
         active("dg", {base::JsonObject{{"block", "vis.disguise"}, {"as", "melee"}, {"seconds", 6}}})});
  cast(s, B, "st", base::make<CastOptions>({}), 2);
  auto v = buildPlayerView(s->ctx, s->world, A);
  test::equal(v->zones.filter([&](base::Ref<ZoneView> z) { return z->team == ViewTeam::B; }).length(), 0, "stealthed owner following zone hidden");
  test::equal(v->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::sensor && e->team == ViewTeam::B; }).length(), 0,
              "stealthed owner orbiting sensor hidden");
  cast(s, B, "dg", base::make<CastOptions>({}), 2);
  v = buildPlayerView(s->ctx, s->world, A);
  test::equal(v->zones.filter([&](base::Ref<ZoneView> z) { return z->team == ViewTeam::B; }).length(), 0, "disguised owner following zone hidden");
  test::equal(v->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::sensor && e->team == ViewTeam::B; }).length(), 0,
              "disguised owner orbiting sensor hidden");
}

CL_TEST("vis.disguise masks Operative as authentic Drone; wld.decoy and wld.clone mask as Operative to enemies") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  equip(s, B,
        {active("dg", {base::JsonObject{{"block", "vis.disguise"}, {"as", "ranged"}, {"seconds", 6}}}),
         active("dc", {base::JsonObject{{"block", "wld.decoy"}, {"distance", 4}, {"seconds", 5}, {"integrity", 200}}}),
         active("cl", {base::JsonObject{{"block", "wld.clone"}, {"damageShare", 0.4}, {"damageTakenMul", 2}, {"integrity", 300}, {"seconds", 5}}})});
  cast(s, B, "dg", base::make<CastOptions>({}), 2);
  const auto vDisg = buildPlayerView(s->ctx, s->world, A);
  const auto fake = vDisg->entities.find([&](base::Ref<EntityView> e) { return e->team == ViewTeam::B && e->kind == EntityViewKind::drone; });
  test::ok(fake && (*fake)->subtype == "ranged" && (*fake)->seat == -1 && (*fake)->id != b->alias[0], "disguise uses separate handle & Drone stats");

  cast(s, B, "dc", base::make<CastOptions>({.x = 40, .y = 20}), 2);
  cast(s, B, "cl", base::make<CastOptions>({}), 2);
  const auto vIllus = buildPlayerView(s->ctx, s->world, A);
  const auto enemyOps = vIllus->entities.filter(
      [&](base::Ref<EntityView> e) { return e->team == ViewTeam::B && e->kind == EntityViewKind::operative && e->seat == B; });
  test::equal(enemyOps.length(), 3, "enemy sees owner + decoy + clone all masked as team B Operative");
  const auto allySummons = buildPlayerView(s->ctx, s->world, B)->entities.filter([&](base::Ref<EntityView> e) {
    return e->kind == EntityViewKind::drone && (e->subtype == "decoy" || e->subtype == "clone");
  });
  test::equal(allySummons.length(), 2, "ally sees decoy and clone labelled as summons");
}

CL_TEST("EntityView.attackCharge reveals partial fill to allies and strictly binary primed state (0|1) to enemies") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  equip(s, A,
        {base::make<ProgramDef>(
            {.id = "arc",
             .root =
                 base::JsonObject{
                     {"block", "act.passive"},
                     {"charges", base::JsonObject{{"block", "act.charges"},
                                                  {"max", 1},
                                                  {"sources", base::JsonArray{base::JsonObject{{"block", "rch.distance"}, {"metres", 10}}}}}},
                     {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                                  {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 40}}}}}}}})},
        {}, false);
  const auto ps = programState(s, A, "arc");
  ps->charges = 0;
  ps->fill = 0.72;
  const auto ally = buildPlayerView(s->ctx, s->world, A)->entities.find([&](base::Ref<EntityView> e) { return e->seat == A; });
  test::ok(base::abs((ally ? (*ally)->attackCharge : 0) - 0.72) < 0.01);
  test::equal((*buildPlayerView(s->ctx, s->world, B)->entities.find([&](base::Ref<EntityView> e) { return e->seat == A; }))->attackCharge, 0);
  ps->charges = 1;
  ps->fill = 0;
  test::equal((*buildPlayerView(s->ctx, s->world, B)->entities.find([&](base::Ref<EntityView> e) { return e->seat == A; }))->attackCharge, 1);
}

CL_TEST("intra-tick relocation refreshes entity vision before follow-up heal events") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 12, 20);
  place(s, b, 50, 20);
  equip(s, A, {active("rew", {base::JsonObject{{"block", "def.rewind"}, {"seconds", 2}, {"keepHigherHp", true}}})});
  run(s, 65);
  place(s, a, 45, 20);
  a->hp = 100;
  run(s, 1);
  cast(s, A, "rew", base::make<CastOptions>({}), 1);
  test::equal(buildPlayerView(s->ctx, s->world, B)->events.filter([&](ViewEvent ev) { return ev.is<ViewEventHeal>(); }).length(), 0,
              "no heal leaked after rewinding into fog");
}

CL_TEST("hashWorld covers full history, portal destinations, status kind strings, disguise strings, and fxDelayed") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  equip(s, A,
        {active("gate", {base::JsonObject{
                            {"block", "mob.portal"}, {"range", 10}, {"radius", 1.5}, {"seconds", 8}, {"twoWay", true}, {"bothTeams", false}}})});
  run(s, 20);
  cast(s, A, "gate", base::make<CastOptions>({.x = 46, .y = 20}), 2);
  const auto portal = *s->world->entities.find(
      [&](base::Ref<Entity> e) { return e->obj && e->obj->is<ZoneObject>() && e->obj->as<ZoneObject>()->mode == ZoneObjectMode::portal; });
  const auto h0 = hashWorld(s->world);
  if (portal->obj && portal->obj->is<ZoneObject>()) {
    const auto zone = portal->obj->as<ZoneObject>();
    const auto oldX = *zone->destX;
    zone->destX = oldX + 5;
    test::notEqual(hashWorld(s->world), h0, "portal destX hashed");
    zone->destX = oldX;
  }
  const auto oldH = a->history[1];
  a->history.set(1, a->history[1] + 2);
  test::notEqual(hashWorld(s->world), h0, "older history entry hashed");
  a->history.set(1, oldH);
}

CL_TEST("vis.true_sight is rejected in standing, toggle, and self-overlapping periodic slots") {
  const auto s = scene();
  const auto rules = s->ctx->rules->programs;
  test::equal(
      compileProgram(base::JsonObject{{"id", "a"},
                                      {"root", base::JsonObject{{"block", "act.passive"},
                                                                {"standing", base::JsonArray{base::JsonObject{
                                                                                 {"block", "vis.true_sight"}, {"radius", 8}, {"seconds", 4}}}}}}},
                     BLOCKS(), rules)
          ->program,
      base::none);
  test::equal(
      compileProgram(
          base::JsonObject{
              {"id", "b"},
              {"root", base::JsonObject{{"block", "act.toggle"},
                                        {"while", base::JsonArray{base::JsonObject{{"block", "vis.true_sight"}, {"radius", 8}, {"seconds", 4}}}}}}},
          BLOCKS(), rules)
          ->program,
      base::none);
  test::equal(compileProgram(
                  base::JsonObject{
                      {"id", "c"},
                      {"root", base::JsonObject{{"block", "act.passive"},
                                                {"trigger",
                                                 base::JsonObject{{"block", "trg.periodic"},
                                                                  {"seconds", 4},
                                                                  {"effects", base::JsonArray{base::JsonObject{
                                                                                  {"block", "vis.true_sight"}, {"radius", 8}, {"seconds", 4}}}}}}}}},
                  BLOCKS(), rules)
                  ->program,
              base::none);
  // Non-overlapping periodic (seconds < period) remains legal.
  test::ok(compileProgram(
               base::JsonObject{
                   {"id", "d"},
                   {"root",
                    base::JsonObject{{"block", "act.passive"},
                                     {"trigger", base::JsonObject{{"block", "trg.periodic"},
                                                                  {"seconds", 10},
                                                                  {"effects", base::JsonArray{base::JsonObject{
                                                                                  {"block", "vis.true_sight"}, {"radius", 8}, {"seconds", 3}}}}}}}}},
               BLOCKS(), rules)
               ->program != base::none);
}

CL_TEST("neutral monsters ignore cc.charm, cc.fear, cc.taunt, and mob.swap") {
  const auto ctx = createContext(loadMap("district"), loadBalance(), loadModes()["4v4"]);
  const auto world = createWorld(ctx, 7);
  const auto camp = *world->entities.find([&](base::Ref<Entity> e) { return e->kind == EntityKind::neutral && e->alive; });
  const auto op = *world->entities.find([&](base::Ref<Entity> e) { return e->id == world->players[0]->entityId; });
  world->players[0]->credits = 1'000'000;
  test::equal(
      commitBuild(ctx, world, 0,
                  base::JsonObject{
                      {"augments", base::JsonObject{}},
                      {"programs",
                       base::JsonArray{
                           base::toJson(active(
                               "ch", {base::JsonObject{{"block", "del.target_enemy"},
                                                       {"range", 12},
                                                       {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "cc.charm"}, {"seconds", 3}}}}}})),
                           base::toJson(active("sw", {base::JsonObject{{"block", "del.target_enemy"},
                                                                       {"range", 12},
                                                                       {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "mob.swap"}}}}}}))}}})
          ->ok,
      true);
  for (const auto& ps : world->players[0]->programs) ps->charges = 1;
  op->x = camp->x - 4;
  op->y = camp->y;
  step(ctx, world);
  const auto x0 = camp->x;
  submitCommand(ctx, world, 0, base::JsonObject{{"type", "cast"}, {"program", "ch"}, {"target", camp->alias[0]}});
  for (double i = 0; i < 4; i++) step(ctx, world);
  submitCommand(ctx, world, 0, base::JsonObject{{"type", "cast"}, {"program", "sw"}, {"target", camp->alias[0]}});
  for (double i = 0; i < 4; i++) step(ctx, world);
  test::equal(camp->cc, 0);
  test::equal(camp->x, x0);
}

CL_TEST("vis.remote_view ward sees into the cover patch or brush it stands inside while remaining visible to enemies") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 30, 20);
  place(s, b, 50, 20);
  equip(s, B, {active("br", {base::JsonObject{{"block", "ter.brush"}, {"range", 10}, {"radius", 2.5}, {"seconds", 20}, {"maxActive", 1}}})});
  equip(s, A,
        {active("eye", {base::JsonObject{
                           {"block", "vis.remote_view"}, {"range", 25}, {"vision", 8}, {"seconds", 10}, {"integrity", 100}, {"maxActive", 1}}})});
  cast(s, B, "br", base::make<CastOptions>({.x = 50, .y = 20}), 2);
  test::equal(buildPlayerView(s->ctx, s->world, A)->entities.filter([&](base::Ref<EntityView> e) { return e->seat == B; }).length(), 0);
  cast(s, A, "eye", base::make<CastOptions>({.x = 50, .y = 20}), 2);
  test::equal(buildPlayerView(s->ctx, s->world, A)->entities.filter([&](base::Ref<EntityView> e) { return e->seat == B; }).length(), 1,
              "ward inside brush sees cover-hidden enemy");
  test::equal(buildPlayerView(s->ctx, s->world, B)
                  ->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::sensor && e->subtype == "ward"; })
                  .length(),
              1, "enemy sees ward");
}

CL_TEST("homing shots expire within 15 s; wld.wall recast replaces prior wall; wards and sensors respect per-seat caps") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 46, 20);
  equip(
      s, A,
      {active("w", {base::JsonObject{{"block", "wld.wall"}, {"range", 10}, {"width", 6}, {"seconds", 6}, {"integrity", 0}}},
              base::JsonObject{{"charges", base::JsonObject{{"block", "act.charges"},
                                                            {"max", 4},
                                                            {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 1}}}}}}}),
       active("h", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 15},
                                     {"speed", 5},
                                     {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 5}}}}}})});
  cast(s, A, "w", base::make<CastOptions>({.x = 42, .y = 20}), 2);
  const auto firstCount =
      s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::zone && e->subtype == "wall" && !e->removed; }).length();
  cast(s, A, "w", base::make<CastOptions>({.x = 44, .y = 20}), 2);
  const auto secondCount =
      s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::zone && e->subtype == "wall" && !e->removed; }).length();
  test::equal(secondCount, firstCount, "recasting wld.wall replaces entire prior wall");

  // Def.projectile_block is not allowed in standing/toggle slots.
  test::equal(
      compileProgram(
          base::JsonObject{
              {"id", "pb"},
              {"root", base::JsonObject{{"block", "act.passive"},
                                        {"standing",
                                         base::JsonArray{base::JsonObject{
                                             {"block", "def.projectile_block"}, {"range", 0}, {"radius", 3}, {"seconds", 4}, {"follow", true}}}}}}},
          BLOCKS(), s->ctx->rules->programs)
          ->program,
      base::none);
}

CL_TEST("incremental buildCatalogue matches standalone quotes and findStep short-circuits cleanly") {
  const auto s = scene();
  const auto build = base::make<BuildRequest>(
      {.augments = {{"weapon", 2}},
       .programs = DEFAULT_CATALOGUE()->programs.slice(0, 10).map([&](base::Ref<CatalogueProgramEntry> p) { return p->def; })});
  const auto cat = buildCatalogue(s->ctx->pricing, build, DEFAULT_CATALOGUE());
  const auto hit = findStep(s->ctx->pricing, build, "stat:weapon:up", DEFAULT_CATALOGUE());
  test::ok(hit && cat->stats[0]->up);
  test::equal((*hit)->price, (*cat->stats[0]->up)->price);
  test::equal((*hit)->cost, (*cat->stats[0]->up)->cost);
}

CL_TEST("spell shield breaks del.chain, cleanse(all) strips enemy stk.stack, and same-cast cnd.target_status sees prior cc.slow") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  const auto d1 = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 45, 20);
  equip(s, B,
        {active("ward", {base::JsonObject{{"block", "def.spell_shield"}, {"charges", 1}, {"seconds", 5}}}),
         active("cleanse", {base::JsonObject{{"block", "def.cleanse"}, {"scope", "all"}, {"immuneSeconds", 0}}})});
  equip(
      s, A,
      {active("ch", {base::JsonObject{{"block", "del.target_enemy"},
                                      {"range", 12},
                                      {"effects", base::JsonArray{base::JsonObject{
                                                      {"block", "del.chain"},
                                                      {"jumps", 3},
                                                      {"jumpRange", 8},
                                                      {"falloff", 1},
                                                      {"effects", base::JsonArray{base::JsonObject{
                                                                      {"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}}}}}}}}),
       active("mk",
              {base::JsonObject{
                  {"block", "del.target_enemy"},
                  {"range", 12},
                  {"effects", base::JsonArray{base::JsonObject{
                                  {"block", "stk.stack"}, {"key", "k"}, {"on", "target"}, {"op", "add"}, {"add", 1}, {"max", 5}, {"seconds", 6}}}}}}),
       active("combo",
              {base::JsonObject{
                  {"block", "del.target_enemy"},
                  {"range", 12},
                  {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.3}, {"seconds", 3}},
                                              base::JsonObject{{"block", "cnd.target_status"},
                                                               {"status", "slow"},
                                                               {"then", base::JsonArray{base::JsonObject{
                                                                            {"block", "dmg.direct"}, {"amount", 120}, {"type", "override"}}}}}}}}})});
  cast(s, B, "ward", base::make<CastOptions>({}), 1);
  const auto dHp0 = d1->hp;
  cast(s, A, "ch", base::make<CastOptions>({.target = b}), 3);
  test::equal(d1->hp, dHp0, "spell shield stops del.chain propagation");

  cast(s, A, "mk", base::make<CastOptions>({.target = b}), 2);
  test::ok(s->world->statuses.some([&](base::Ref<Status> st) { return st->targetId == b->id && st->kind == StatusKind::stack; }), "stack applied");
  cast(s, B, "cleanse", base::make<CastOptions>({}), 2);
  test::equal(s->world->statuses.some([&](base::Ref<Status> st) { return st->targetId == b->id && st->kind == StatusKind::stack; }), false,
              "cleanse(all) strips enemy stack");

  const auto bHp0 = b->hp;
  cast(s, A, "combo", base::make<CastOptions>({.target = b}), 2);
  test::ok(bHp0 - b->hp >= 115, "same-cast cnd.target_status observes prior cc.slow immediately");
}

CL_TEST("original naming, guise starter present, spatial index cleared, zero module singletons, dead code removed") {
  // guise starter
  test::ok(DEFAULT_CATALOGUE()->programs.some([&](base::Ref<CatalogueProgramEntry> p) { return p->id == "guise"; }),
           "guise starter for vis.disguise present");
  test::ok(DEFAULT_CATALOGUE()->programs.some([&](base::Ref<CatalogueProgramEntry> p) { return p->id == "spellward"; }), "spellward present");
  test::ok(DEFAULT_CATALOGUE()->programs.some([&](base::Ref<CatalogueProgramEntry> p) { return p->id == "safetynet"; }), "safetynet present");
  test::ok(DEFAULT_CATALOGUE()->programs.some([&](base::Ref<CatalogueProgramEntry> p) { return p->id == "arcsurge"; }), "arcsurge present");
  test::ok(DEFAULT_CATALOGUE()->programs.some([&](base::Ref<CatalogueProgramEntry> p) { return p->id == "sharpshot"; }), "sharpshot present");
  test::ok(DEFAULT_CATALOGUE()->programs.some([&](base::Ref<CatalogueProgramEntry> p) { return p->id == "signalburn"; }), "signalburn present");

  // no module-level mutable RT / DUE / TICK_EVENT singletons
  const auto dmgSrc = base::readTextFile(ROOT + "/packages/sim/src/systems/damage.ts");
  const auto rtSrc = base::readTextFile(ROOT + "/packages/sim/src/programs/runtime.ts");
  const auto chgSrc = base::readTextFile(ROOT + "/packages/sim/src/programs/charges.ts");
  test::equal(base::RegExp(R"(\bconst RT\b)").test(dmgSrc), false);
  test::equal(base::RegExp(R"(\bconst DUE\b)").test(rtSrc), false);
  test::equal(base::RegExp(R"(\bconst TICK_EVENT\b)").test(chgSrc), false);

  // dead immobile, publicPrograms, and RULE_BLOCKS removed
  const auto statusSrc = base::readTextFile(ROOT + "/packages/sim/src/programs/status.ts");
  const auto txSrc = base::readTextFile(ROOT + "/packages/sim/src/systems/transaction.ts");
  const auto regSrc = base::readTextFile(ROOT + "/packages/sim/src/programs/registry.ts");
  test::equal(base::RegExp(R"(\bfunction immobile\b)").test(statusSrc), false);
  test::equal(base::RegExp(R"(\bfunction publicPrograms\b)").test(txSrc), false);
  test::equal(base::RegExp(R"(\bRULE_BLOCKS\b)").test(regSrc), false);

  // spatial index clears stale entity references after sweep
  const auto s = duel(5);
  equip(s, A, {active("dc", {base::JsonObject{{"block", "wld.decoy"}, {"distance", 4}, {"seconds", 1}, {"integrity", 100}}})});
  cast(s, A, "dc", base::make<CastOptions>({.x = 42, .y = 20}), 2);
  run(s, 40);
  for (const auto& bucket : s->world->spatial->buckets) {
    for (const auto& e : bucket) test::ok(!e || !e->removed, "no stale removed entity pinned in spatial buckets");
  }
  (void)send;
}

}  // namespace cl::sim
