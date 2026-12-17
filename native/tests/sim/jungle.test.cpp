#include "base/test.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

static base::Array<base::Ref<Entity>> campMembers(base::Ref<Scene> s, double camp = 0);

static base::Array<base::Ref<Entity>> campMembers(base::Ref<Scene> s, double camp) {
  return s->world->camps[camp]->members.map([&](double id) { return *getEntity(s->world, id); });
}

CL_TEST("jungle: a camp appears at the first spawn time and stands at its post") {
  const auto s = scene();
  const auto members = campMembers(s);
  test::equal(members.length(), 2, "a strays camp has two members");
  test::ok(members.every([&](auto m) { return !m->alive; }), "not there before the first spawn");
  run(s, 30 * 30 + 1);
  test::ok(members.every([&](auto m) { return m->alive && m->hp == 350; }));
  const auto before = members.map([&](auto m) { return base::Array<double>{m->x, m->y}; });
  run(s, 5 * 30);
  test::deepEqual(members.map([&](auto m) { return base::Array<double>{m->x, m->y}; }), before, "neutrals do not wander");
}

CL_TEST("jungle: neutrals leave a bystander alone and hit back when attacked") {
  const auto s = scene();
  run(s, 30 * 30 + 1);
  const auto a = operative(s, 0);
  const auto members = campMembers(s);
  place(s, a, 37, 6);
  run(s, 5 * 30);
  test::equal(a->hp, 600, "standing next to a camp is safe");
  orderAttack(s, 0, members[0]);
  run(s, 4 * 30);
  test::ok(members[0]->hp < 350, "the camp takes damage");
  test::ok(a->hp < 600, "and hits back");
  test::ok(members.every([&](auto m) { return m->targetId == a->id; }), "the whole camp turns on the attacker");
}

CL_TEST("jungle: neutrals give up beyond their leash, walk home and recover") {
  const auto s = scene();
  run(s, 30 * 30 + 1);
  const auto a = operative(s, 0);
  const auto members = campMembers(s);
  place(s, a, 37, 6);
  orderAttack(s, 0, members[0]);
  run(s, 3 * 30);
  const auto hurt = members[0]->hp;
  test::ok(hurt < 350);
  send(s, 0, base::make<CommandMove>({.x = 20, .y = 22}));
  run(s, 12 * 30);
  test::ok(members.every([&](auto m) { return m->targetId == 0; }));
  test::ok(members.every([&](auto m) { return base::abs(m->x - m->homeX) < 0.4 && base::abs(m->y - m->homeY) < 0.4; }), "back at their posts");
  test::equal(members[0]->hp, 350, "recovered");
}

CL_TEST("jungle: killing a camp member pays its last hitter; the camp returns after its respawn time") {
  const auto s = scene();
  run(s, 30 * 30 + 1);
  const auto a = operative(s, 0);
  const auto members = campMembers(s);
  const auto before = s->world->players[0]->credits;
  hit(s, members[0], 9999, a);
  run(s, 1);
  test::ok(s->world->players[0]->credits - before >= 35 && s->world->players[0]->credits - before <= 36);
  test::equal(s->world->players[0]->campKills, 1);
  test::equal(s->world->camps[0]->respawnTick, -1, "one member is still alive");
  hit(s, members[1], 9999, a);
  run(s, 1);
  const auto cleared = s->world->tick - 1;
  test::equal(s->world->camps[0]->respawnTick, cleared + 90 * 30);
  run(s, 90 * 30 - 5);
  test::ok(members.every([&](auto m) { return !m->alive; }));
  run(s, 10);
  test::ok(members.every([&](auto m) { return m->alive && m->hp == m->maxHp && m->x == m->homeX; }));
}

CL_TEST("jungle: Drones ignore neutrals") {
  const auto s = scene(base::make<SceneOptions>({.waves = true}));
  run(s, 60 * 30);
  test::ok(campMembers(s).every([&](auto m) { return m->hp == m->maxHp; }));
}

// The rules of the buffs, the Relay and the Wrecker are tested in objectives.test.ts (M5).
CL_TEST("jungle: the Relay is a mast that cannot be attacked or damaged") {
  const auto s = scene(base::make<SceneOptions>({.map = loadMap("district"), .teamSize = 4}));
  const auto a = operative(s, 0);
  const auto relay = *s->world->entities.find([&](auto e) { return e->subtype == "relay"; });
  test::ok(relay->inert);
  test::equal(s->ctx->balance->objectives->relay->implemented, true);
  test::equal(s->ctx->balance->objectives->wrecker->implemented, true);
  place(s, a, relay->x + 3, relay->y);
  send(s, 0, base::make<CommandAttack>({.target = aliasFor(s, 0, relay)}));
  runUntilApplied(s);
  test::equal(privateEvents(s, 0, "rejected")[0]["reason"], "notTargetable");
  hit(s, relay, 9999, a);
  run(s, 1);
  test::equal(relay->hp, relay->maxHp);
  test::equal(relay->alive, true);
}

CL_TEST("jungle: a buff that is switched off in the data still drops a pickup, which can be collected and does nothing") {
  const auto s =
      scene(base::make<SceneOptions>({.map = loadMap("district"),
                                      .teamSize = 4,
                                      .balance = base::JsonObject{{"buffs", base::JsonObject{{"BITE", base::JsonObject{{"implemented", false}}}}}}}));
  run(s, 30 * 30 + 1);
  const auto a = operative(s, 0);
  const auto campIndex = s->ctx->map->camps.findIndex([&](auto c) { return c->buff.has() && *c->buff == "BITE"; });
  const auto def = s->ctx->map->camps[campIndex];
  place(s, a, def->x + 3, def->y);
  for (const auto m : campMembers(s, campIndex)) hit(s, m, 9999, a);
  run(s, 1);
  const auto pickup = s->world->entities.find([&](auto e) { return e->kind == EntityKind::pickup; });
  test::ok(pickup.has(), "the pickup lies at the camp");
  test::equal((*pickup)->subtype, "BITE");
  test::equal(s->ctx->balance->buffs["BITE"]->implemented, false);
  const auto stats = base::stringify(base::Array<double>{a->atkDamage, a->maxHp, a->speed, a->atkCooldown, a->plating, a->vision});
  send(s, 0, base::make<CommandMove>({.x = def->x, .y = def->y}));
  base::Opt<SimEvent> taken = base::none;
  for (double i = 0; i < 90 && !taken.has(); i++) {
    run(s, 1);
    taken = s->world->events.find([&](SimEvent e) { return e.is<SimEventPickup>(); });
  }
  test::ok(taken.has() && (*taken).is<SimEventPickup>() && (*taken).as<SimEventPickup>()->seat == 0 && (*taken).as<SimEventPickup>()->buff == "BITE");
  test::ok(!s->world->entities.some([&](auto e) { return e->kind == EntityKind::pickup; }), "collected");
  test::equal(base::stringify(base::Array<double>{a->atkDamage, a->maxHp, a->speed, a->atkCooldown, a->plating, a->vision}), stats, "no effect yet");
}

CL_TEST("jungle: an uncollected pickup expires") {
  const auto s = scene(base::make<SceneOptions>({.map = loadMap("district"), .teamSize = 4}));
  run(s, 30 * 30 + 1);
  const auto campIndex = s->ctx->map->camps.findIndex([&](auto c) { return c->buff.has() && *c->buff == "ESCORT"; });
  for (const auto m : campMembers(s, campIndex)) hit(s, m, 9999, operative(s, 0));
  run(s, 1);
  test::ok(s->world->entities.some([&](auto e) { return e->kind == EntityKind::pickup; }));
  run(s, 30 * 30 + 1);
  test::ok(!s->world->entities.some([&](auto e) { return e->kind == EntityKind::pickup; }));
}

}  // namespace cl::sim
