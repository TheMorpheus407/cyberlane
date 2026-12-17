// The Uplink as part of every Operative (content/balance.json, `innateUplink`; balance round 2): with the switch
// on every Operative holds the Uplink from the first tick, it is not part of the price, it cannot be sold or
// replaced and its id is reserved. With the switch off the rules are those from before the switch.
#include "base/test.h"
#include "sim/content/rules.h"
#include "sim/context.h"
#include "sim/pricing/preview.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/systems/hashState.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"
#include "sim/view/view.h"
#include "sim/world/world.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Ref<ProgramDef> shippedUplink();

static base::Ref<ProgramDef> NUKE() {
  static thread_local const auto value =
      targeted("nuke", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 150}}}, 10,
               {{"charges",
                 base::JsonObject{
                     {"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 20}}}}}}});
  return value;
}

static base::Ref<ProgramDef> shippedUplink() {
  const auto data = loadBalance()->innateUplink;
  test::ok(data, "balance.json has the block innateUplink");
  return base::castJson<base::Ref<ProgramDef>>(data->definition);
}

CL_TEST("defaults: balance.json ships the innate Uplink switched on, with a legal definition under the id uplink") {
  const auto data = loadBalance()->innateUplink;
  test::ok(data);
  test::equal(data->enabled, true, "to switch it off: innateUplink.enabled false (and this expectation)");
  const auto s = scene(base::make<SceneOptions>({.uplink = true}));
  const auto innate = innatePrograms(s->ctx->rules);
  test::equal(innate.length(), 1);
  test::equal(innate[0]->id, "uplink");
  test::equal(innate[0]->innate, true);
  test::equal(innate[0]->kind, ProgramKind::channel);
  test::equal(innatePrograms(scene()->ctx->rules).length(), 0, "switched off there is none");
}

CL_TEST("innate Uplink: every Operative holds it from the first tick, empty, outside its build and outside the price") {
  const auto s = scene(base::make<SceneOptions>({.uplink = true}));
  for (const auto& p : s->world->players) {
    test::deepEqual(p->programs.map([](base::Ref<ProgramState> ps) { return ps->prog->id; }), base::Array<std::string>{"uplink"},
                    "held: it has a state and can be cast");
    test::deepEqual(p->build->programs, base::Array<base::Ref<ProgramDef>>{}, "not bought: the build is what was bought");
    test::equal(p->programs[0]->charges, 0, "it starts without a charge, like a Program that was just bought");
    test::equal(p->price, 0);
    test::equal(p->revision, 0);
  }
  const auto view = buildPlayerView(s->ctx, s->world, 0);
  test::deepEqual(view->self->build->programs, base::Array<base::Ref<ProgramDef>>{});
  test::deepEqual(view->self->programs.map([](base::Ref<ProgramStateView> ps) { return ps->id; }), base::Array<std::string>{"uplink"},
                  "its charge is in the own view");
  test::equal(view->self->buildPrice, 0);
  for (const auto& info : view->players) {
    test::deepEqual(info->build->programs, base::Array<base::Ref<ProgramDef>>{},
                    "nobody's public build lists it: it is in the balance data, the same for all");
    test::equal(info->buildPrice, 0);
  }
}

CL_TEST("innate Uplink: it recharges, channels and takes its owner home without a purchase") {
  const auto s = scene(base::make<SceneOptions>({.uplink = true}));
  const auto a = operative(s, A);
  place(s, a, 40, 20);
  const double seconds = shippedUplink()->root["charges"]["sources"][0]["seconds"].asNumber();
  run(s, seconds * 30 + 3);
  test::equal(programState(s, A, "uplink")->charges, 1);
  test::equal(cast(s, A, "uplink", base::make<CastOptions>({}), 30)->reason, base::none);
  test::ok(base::abs(a->x - 40) < 0.01, "still channelling after a second");
  run(s, 5 * 30);
  test::ok(base::abs(a->x - 40) > 10, "at its base after the channel");
  test::equal(s->world->players[A]->credits,
              s->ctx->rules->credits->start + base::floor((s->world->tick * s->ctx->rules->credits->passivePerSecond) / 30),
              "nothing was paid for it");
}

CL_TEST("innate Uplink: a build with it, without it and with a copy of it costs the same, and it stays in all three") {
  const auto s = scene(base::make<SceneOptions>({.uplink = true}));
  const auto plain = scene();
  const auto p = s->world->players[0];
  p->credits = 5000;
  const auto uplink = shippedUplink();
  const auto bare = base::make<Build>({.augments = {{"weapon", 1}}, .programs = {NUKE()}});
  const auto listed = base::make<Build>({.augments = {{"weapon", 1}}, .programs = {uplink, NUKE()}});
  const auto copied = base::make<Build>({.augments = {{"weapon", 1}}, .programs = {NUKE(), base::deepClone(uplink)}});
  const double price = buildPrice(plain->ctx, base::toJson(bare));
  test::ok(price > 0);
  test::equal(buildPrice(s->ctx, base::toJson(bare)), price, "the price of the purchases alone");
  test::equal(buildPrice(s->ctx, base::toJson(listed)), price);
  test::equal(buildPrice(s->ctx, base::toJson(copied)), price);
  test::ok(buildPrice(plain->ctx, base::toJson(listed)) > price, "with the switch off the Uplink is bought and has a price");
  test::equal(quoteBuild(s->ctx, s->world, 0, base::toJson(listed))->cost, price);
  const auto done = commitBuild(s->ctx, s->world, 0, base::toJson(bare));
  test::ok(done->ok, done->reason.orElse(""));
  test::equal(done->cost, price);
  test::deepEqual(p->build->programs.map([](base::Ref<ProgramDef> d) { return d->id; }), base::Array<std::string>{"nuke"},
                  "the build is what was bought");
  test::deepEqual(p->programs.map([](base::Ref<ProgramState> ps) { return ps->prog->id; }), base::Array<std::string>{"nuke", "uplink"},
                  "the Uplink stays, after what was bought");
  test::equal(p->price, price);
  // A build that lists the Uplink is the same build: the entry is dropped, nothing is charged, nothing doubles.
  const auto same = commitBuild(s->ctx, s->world, 0, base::toJson(listed));
  test::deepEqual(base::JsonArray{same->ok, same->cost}, base::JsonArray{true, 0});
  test::deepEqual(p->programs.map([](base::Ref<ProgramState> ps) { return ps->prog->id; }), base::Array<std::string>{"nuke", "uplink"});
  // Selling everything: the Uplink is not for sale.
  const auto empty = commitBuild(s->ctx, s->world, 0, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{}}});
  test::ok(empty->ok);
  test::deepEqual(p->build->programs, base::Array<base::Ref<ProgramDef>>{});
  test::deepEqual(p->programs.map([](base::Ref<ProgramState> ps) { return ps->prog->id; }), base::Array<std::string>{"uplink"});
  test::equal(p->price, 0);
  // The preview a client or a script uses says the same.
  const auto preview = createPreview(s->ctx->balance, s->ctx->pricingData, s->ctx->windowTicks, s->ctx->teamSize);
  test::equal(preview->price(base::toJson(listed)), price);
  test::equal(preview->price(base::toJson(bare)), price);
}

CL_TEST("innate Uplink: a rebuild keeps its charge and its progress") {
  const auto s = scene(base::make<SceneOptions>({.uplink = true}));
  const auto p = s->world->players[0];
  p->credits = 5000;
  run(s, 20 * 30);
  const double before = programState(s, A, "uplink")->fill;
  test::ok(before > 0, "half way to its charge");
  test::ok(commitBuild(s->ctx, s->world, 0, base::toJson(base::make<Build>({.augments = {}, .programs = {NUKE()}})))->ok);
  test::equal(programState(s, A, "uplink")->fill, before, "a transaction does not reset it");
  run(s, 25 * 30);
  test::equal(programState(s, A, "uplink")->charges, 1);
  test::ok(commitBuild(s->ctx, s->world, 0, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{}}})->ok);
  test::equal(programState(s, A, "uplink")->charges, 1, "and does not take its charge");
}

CL_TEST("innate Uplink: its id is reserved; another Program under it is refused with a reason, and nothing changes") {
  const auto s = scene(base::make<SceneOptions>({.uplink = true}));
  const auto p = s->world->players[0];
  p->credits = 5000;
  const auto faster = base::deepClone(shippedUplink());
  faster->root.asObject().set("seconds", 2);
  const auto q = commitBuild(s->ctx, s->world, 0, base::toJson(base::make<Build>({.augments = {}, .programs = {faster}})));
  test::equal(q->ok, false);
  test::equal(q->reason, "invalidProgram");
  test::match(q->errors.join(" "), "reserved");
  test::equal(p->credits, 5000);
  test::deepEqual(p->build->programs, base::Array<base::Ref<ProgramDef>>{});
  // The same Program under an id of its own is a purchase like any other, next to the innate one.
  const auto own = base::make<ProgramDef>(*faster);
  own->id = "express";
  own->name = "Express";
  const auto done = commitBuild(s->ctx, s->world, 0, base::toJson(base::make<Build>({.augments = {}, .programs = {own}})));
  test::ok(done->ok, done->reason.orElse(""));
  test::ok(done->cost > 0);
  test::deepEqual(p->programs.map([](base::Ref<ProgramState> ps) { return ps->prog->id; }), base::Array<std::string>{"express", "uplink"});
  // Through the command pipeline the refusal reaches the player.
  send(s, 0, base::make<CommandCommit>({.build = base::toJson(base::make<Build>({.augments = {}, .programs = {faster}}))}));
  runUntilApplied(s);
  const auto refused = privateEvents(s, 0, "rejected")[0];
  test::equal(refused["reason"], "invalidProgram");
  test::match(base::castJson<base::Array<std::string>>(refused["errors"]).join(" "), "reserved");
}

CL_TEST("innate Uplink: with the switch off a world is the world from before the switch, tick for tick") {
  const auto map = loadMap("backstreet");
  const auto mode = loadModes()["1v1"];
  const auto off = mergeBalance(loadBalance(), base::JsonObject{{"innateUplink", base::JsonObject{{"enabled", false}}}});
  const auto without = base::deepClone(off);
  without->innateUplink = base::none;
  const auto a = createWorld(createContext(map, off, mode), 3);
  const auto ctxB = createContext(map, without, mode);
  const auto b = createWorld(ctxB, 3);
  const auto ctxA = createContext(map, off, mode);
  test::equal(a->players[0]->programs.length(), 0);
  for (double t = 0; t < 600; t++) {
    step(ctxA, a);
    step(ctxB, b);
  }
  test::equal(hashWorld(a), hashWorld(b));
  // Switched on, the state differs (every seat holds a Program), and two runs of it agree.
  const auto on = mergeBalance(loadBalance(), base::JsonObject{{"innateUplink", base::JsonObject{{"enabled", true}}}});
  const auto ctxC = createContext(map, on, mode);
  const auto c = createWorld(ctxC, 3);
  const auto d = createWorld(ctxC, 3);
  for (double t = 0; t < 600; t++) {
    step(ctxC, c);
    step(ctxC, d);
  }
  test::equal(hashWorld(c), hashWorld(d));
  test::notEqual(hashWorld(c), hashWorld(a));
}

}  // namespace cl::sim
