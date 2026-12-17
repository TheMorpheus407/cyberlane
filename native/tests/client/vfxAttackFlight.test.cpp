#include "client/game/vfxAttackFlight.h"
#include "base/test.h"
#include "client/game/vfxShotContacts.h"
#include "sim/content/data.h"
#include "sim/types.h"

namespace cl::client {

static base::Ref<AttackPrediction> attacker() {
  static thread_local const auto value = base::make<AttackPrediction>({{.x = 0, .y = 0}, "attack", 11, 6});
  return value;
}

static base::Ref<Target> target() {
  static thread_local const auto value = base::make<Target>({{.x = 5, .y = 0}, 0.5, 0.6});
  return value;
}

static base::Ref<ShotViewSelf> self() {
  static thread_local const auto value = base::make<ShotViewSelf>({.id = 7, .attackCooldown = 30, .attackReadyIn = 22, .alive = true});
  return value;
}

static base::Ref<ShotViewEntities> projectile() {
  static thread_local const auto value =
      base::make<ShotViewEntities>({.id = 21, .sourceId = 7, .targetId = 11, .kind = sim::EntityViewKind::projectile, .subtype = "basic"});
  return value;
}

CL_TEST("one forward flight survives launch reconciliation and ends on the rendered damage tick") {
  const auto shots = base::create<AttackFlights>(25, 3, 30);
  double lastX = 0;
  for (double frame = 0; frame < 41; frame++) {
    const double est = 100 + frame / 2;
    const double render = est - 4.5;
    if (est == 109) {
      test::ok(shots->confirm(11, 107));
      shots->onView(base::make<ShotView>({.tick = 109, .self = self(), .entities = {projectile()}}));
    }
    if (est == 113) {
      shots->scheduleHit(11, 112);
      shots->onView(base::make<ShotView>({.tick = 114, .self = self(), .entities = {}}));
    }
    shots->update(frame * 1000 / 60, est, attacker(), [](double) { return target(); }, true, render);
    test::equal(shots->shots.length(), double(render < 112));
    const auto head = shots->shots.get(0);
    if (head) {
      test::ok(head->x >= lastX && head->x <= target()->x - 0.78 * target()->radius);
      lastX = head->x;
    }
    // An old interpolated snapshot still contains this ID for two ticks after impact.
    test::equal(shots->covers(11, 21), est >= 109 && render < 114);
    test::equal(shots->covers(11, 22), false);
  }
}

CL_TEST("a refused order fades in place and cannot claim a later launch against the same target") {
  const auto shots = base::create<AttackFlights>(25, 8, 30);
  shots->setOrder(2);
  shots->update(0, 0, attacker(), [](double) { return target(); }, true);
  shots->renumber(2, 8);
  shots->refused(8, 50);
  const double x = shots->shots[0]->x;
  shots->update(80, 2.4, attacker(), [](double) { return target(); }, true);
  test::equal(shots->shots[0]->x, x);
  test::ok(shots->shots[0]->opacity < 1);
  test::equal(shots->confirm(11, 2), false);
  shots->onView(base::make<ShotView>({.tick = 2, .self = self(), .entities = {projectile()}}));
  test::equal(shots->covers(11, 21), false);
  shots->update(180, 5.4, attacker(), [](double) { return target(); }, true);
  test::equal(shots->shots.length(), 0);
}

CL_TEST("a confirmed projectile keeps flying after its shooter dies, and fades when the target leaves vision") {
  const auto shots = base::create<AttackFlights>(25, 3, 30);
  shots->update(0, 0, attacker(), [](double) { return target(); }, true);
  shots->confirm(11, 2);
  const auto deadSelf = base::make<ShotViewSelf>(*self());
  deadSelf->alive = false;
  shots->onView(base::make<ShotView>({.tick = 3, .self = deadSelf, .entities = {projectile()}}));
  shots->update(100, 3, attacker(), [](double) { return target(); }, false);
  test::ok(shots->shots[0]->travel > 0);
  shots->update(130, 4, attacker(), [](double) { return base::none; }, false);
  shots->update(270, 8, attacker(), [](double) { return base::none; }, false);
  test::equal(shots->shots.length(), 0);
  test::equal(shots->covers(11, 21), true);
}

CL_TEST("in a crossfire each disappearing projectile finishes on its own confirmed damage tick") {
  const auto body = base::make<SampleEntities>({.id = 11,
                                                .kind = sim::EntityViewKind::drone,
                                                .subtype = "melee",
                                                .sourceId = base::none,
                                                .targetId = base::none,
                                                .x = target()->x,
                                                .y = target()->y,
                                                .radius = target()->radius});
  const auto first = base::make<SampleEntities>({.id = projectile()->id,
                                                 .kind = projectile()->kind,
                                                 .subtype = projectile()->subtype,
                                                 .sourceId = projectile()->sourceId,
                                                 .targetId = projectile()->targetId,
                                                 .x = 3,
                                                 .y = 0,
                                                 .radius = 0.15});
  const auto other = base::make<SampleEntities>(*first);
  other->id = 23;
  other->sourceId = 9;
  other->x = 5;
  other->y = 2;
  const auto following = base::make<SampleEntities>(*first);
  following->id = 24;
  following->x = 1;
  const auto before = base::make<ShotContactsSample>({.tick = 8, .entities = {body, following, other, first}, .structures = {}, .events = {}});
  const auto hit = base::make<sim::ViewEventDamage>({.type = sim::ViewEventTag::damage,
                                                     .tick = 9,
                                                     .target = 11,
                                                     .attacker = 7,
                                                     .amount = 20,
                                                     .damageType = sim::DamageType::kinetic,
                                                     .sourceKind = sim::SourceKind::drone});
  const auto after = base::make<ShotContactsSample>(*before);
  after->tick = 12;
  after->entities = {body, following};
  const auto otherHit = base::make<sim::ViewEventDamage>(*hit);
  otherHit->attacker = 9;
  otherHit->tick = 11;
  after->events = {hit, otherHit};
  const auto paths = finalApproaches(before, after);
  const auto firstPath = paths.get(21);
  test::equal(firstPath ? base::Opt<double>(firstPath->end) : base::none, 9);
  const auto otherPath = paths.get(23);
  test::equal(otherPath ? base::Opt<double>(otherPath->end) : base::none, 11);
  test::equal(paths.size(), 2);
  // The snapshot at tick 8 precedes resolution of tick 8. The following packet carries its hit.
  const auto boundarySample = base::make<ShotContactsSample>(*after);
  const auto boundaryHit = base::make<sim::ViewEventDamage>(*hit);
  boundaryHit->tick = before->tick;
  boundarySample->events = {boundaryHit};
  const auto boundary = finalApproaches(before, boundarySample);
  const auto boundaryPath = boundary.get(first->id);
  test::equal(boundaryPath ? base::Opt<double>(boundaryPath->end) : base::none, before->tick);
  test::equal(boundary.has(following->id), false);
}

CL_TEST("a hidden melee flight still confirms and covers the server basic projectile") {
  const auto shots = base::create<AttackFlights>(25, 3, 30);
  test::equal(shots->update(0, 100, attacker(), [](double) { return target(); }, true, 95.5), true);
  shots->shots[0]->hideBolt = true;
  test::equal(shots->confirm(11, 102), true);
  shots->onView(base::make<ShotView>({.tick = 103, .self = self(), .entities = {projectile()}}));
  test::equal(shots->covers(11, 21), true);
  shots->scheduleHit(11, 106);
  shots->onView(base::make<ShotView>({.tick = 107, .self = self(), .entities = {}}));
  shots->update(300, 112, attacker(), [](double) { return target(); }, true, 107.5);
  test::equal(shots->shots.length(), 0);
  test::equal(shots->covers(11, 21), false);
}

CL_TEST("a started attack is shown when ready although the target has left range; one not started is not") {
  // Ready at tick 122: the attack starts ATTACK_WINDUP_TICKS (7) before, if the target is in range then.
  const auto started = base::create<AttackFlights>(25, 3, 30);
  started->onView(base::make<ShotView>({.tick = 100, .self = self(), .entities = {}}));
  auto at = base::make<Target>(*target());
  test::equal(started->update(0, 114, attacker(), [&](double) { return at; }, true), false);
  test::equal(started->swing, base::none, "not yet");
  started->update(0, 116, attacker(), [&](double) { return at; }, true);
  test::equal(started->swing, 11, "started with the target in range");
  at = base::make<Target>(*target());
  at->x = 9;
  test::equal(started->update(0, 120, attacker(), [&](double) { return at; }, true), false);
  test::equal(started->update(0, 122, attacker(), [&](double) { return at; }, true), true, "released at ready, out of range");
  test::equal(started->swing, base::none);

  const auto missed = base::create<AttackFlights>(25, 3, 30);
  missed->onView(base::make<ShotView>({.tick = 100, .self = self(), .entities = {}}));
  test::equal(missed->update(0, 114, attacker(), [&](double) { return at; }, true), false);
  test::equal(missed->update(0, 122, attacker(), [&](double) { return at; }, true), false, "the target left range before the start");
  test::equal(missed->nextReadySeconds(122, attacker(), [&](double) { return at; }, true), base::none);
}

CL_TEST("a shot whose target runs lasts as long as the core's shot is in flight") {
  const auto shots = base::create<AttackFlights>(25, 3, 30);
  shots->update(0, 0, attacker(), [](double) { return target(); }, true);
  shots->confirm(11, 2);
  shots->onView(base::make<ShotView>({.tick = 3, .self = self(), .entities = {projectile()}}));
  // The target ran far: three seconds after the foreseen hit the core's shot is still in the views.
  const auto far = base::make<Target>(*target());
  far->x = 60;
  shots->update(3300, 99, attacker(), [&](double) { return far; }, true);
  shots->onView(base::make<ShotView>({.tick = 99, .self = self(), .entities = {projectile()}}));
  shots->update(3400, 102, attacker(), [&](double) { return far; }, true);
  test::equal(shots->shots.length(), 1);
  test::equal(shots->shots[0]->withdrawn, base::none, "the shown shot is not taken back while the core's flies");
  test::ok(shots->shots[0]->x > 5, "and has followed its target");
  // The core's shot hits: the shown one ends on the rendered tick of the damage.
  shots->scheduleHit(11, 104);
  shots->onView(base::make<ShotView>({.tick = 105, .self = self(), .entities = {}}));
  shots->update(3600, 110, attacker(), [&](double) { return far; }, true);
  test::equal(shots->shots.length(), 0);
  test::equal(shots->stats->takenBack, 0);
}

CL_TEST("a foreseen attack starts only when the core is sure to start it: the target's place in the newest view and its drift decide") {
  const auto shots = base::create<AttackFlights>(25, 3, 30);
  // Drawn 5 m away, but the newest view has the target at 6.3 m and it can have walked 0.4 m since: out of the 6.5 m reach.
  const auto fleeing = base::make<Target>(*target());
  fleeing->serverX = 6.3;
  fleeing->serverY = 0;
  fleeing->drift = 0.4;
  test::equal(shots->update(0, 0, attacker(), [&](double) { return fleeing; }, true), false);
  test::equal(shots->shots.length(), 0);
  // At 5.9 m with the same drift it is surely in range.
  const auto nearer = base::make<Target>(*fleeing);
  nearer->serverX = 5.9;
  test::equal(shots->update(16, 0.5, attacker(), [&](double) { return nearer; }, true), true);
  test::equal(shots->shots.length(), 1);
  // The own Operative counts where the prediction has it, not where it is drawn.
  const auto behind = base::create<AttackFlights>(25, 3, 30);
  const auto back = base::make<AttackPrediction>(*attacker());
  back->coreX = -2;
  back->coreY = 0;
  test::equal(behind->update(0, 0, back, [](double) { return target(); }, true), false);
  const auto closer = base::make<AttackPrediction>(*attacker());
  closer->coreX = -1;
  closer->coreY = 0;
  test::equal(behind->update(16, 0.5, closer, [](double) { return target(); }, true), true);
}

}  // namespace cl::client
