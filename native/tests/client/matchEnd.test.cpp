// Nothing of the fight sounds after the deciding view (src/audio/matchEnd.ts, the own attack prediction in game.ts,
// the gate in the engine). Without the gate the own attack's sound fired on after the victory.
#include "client/audio/matchEnd.h"
#include "base/test.h"
#include "client/audio/announcerModel.h"
#include "client/audio/soundMap.h"
#include "client/audio/voiceDirector.h"
#include "client/game/vfxAttackFlight.h"
#include "protocol/messages.h"

namespace cl::client {
namespace {

/** The tick of the view that names the winner; the server sends no view after it. */
constexpr double END = 145;

static base::Ref<AttackPrediction> attacker() {
  static thread_local const auto value = base::make<AttackPrediction>({{0, 0}, "attack", 11, 6});
  return value;
}

static base::Ref<Target> target() {
  static thread_local const auto value = base::make<Target>({{5, 0}, 0.5, 0.6});
  return value;
}

struct Start {
  double tick;
  std::string id;
};
CL_FIELDS(Start, tick, id);

CL_TEST("every figure: its basic attack sounds while the match runs, and no attack sound starts from the deciding view on") {
  for (const auto& figure : protocol::FIGURES()) {
    AttackFlights shots(25, 3, 30);
    const base::Array<base::Ref<Start>> starts = {};
    double releasesAfter = 0;
    // 60 frames a second from tick 100 to 190: the own Operative stands in range of its target the whole time.
    for (double frame = 0; frame <= 180; frame++) {
      const double est = 100 + frame / 2;
      const base::Null<std::string> winner = est >= END ? base::Null<std::string>("A") : base::none;
      const bool fired = shots.update(frame * 1000 / 60, est, attacker(), [](double) { return target(); }, stillFighting(true, winner), est - 4.5);
      if (!fired) continue;
      if (winner.has()) releasesAfter++;
      for (const bool melee : {false, true}) {
        for (const auto& r : operativeAttackSounds(base::str(figure), melee, true, base::make<OperativeAttackSoundsPos>({}))) {
          if (!winner.has() || effectAfterEnd(r->id)) starts.push(base::make<Start>({.tick = est, .id = r->id}));
        }
      }
    }
    test::ok(starts.some([&](base::Ref<Start> s) { return s->tick < END && figureAttackVariants(base::str(figure)).includes(s->id); }),
             base::cat(figure, " attacked with its own sound before the end"));
    test::equal(releasesAfter, 0, base::cat(figure, ": the prediction released an attack after the end"));
    test::deepEqual(starts.filter([](base::Ref<Start> s) { return s->tick >= END; }), base::Array<base::Ref<Start>>{}, base::str(figure));
  }
}

CL_TEST("after the end: every figure's kit sounds and every fight effect are refused; the Core's fall and the interface play") {
  for (const auto& figure : protocol::FIGURES()) {
    const auto ids = figureAttackVariants(base::str(figure)).map([](std::string id) -> base::Null<std::string> { return id; });
    ids.push(figureHitCue(base::str(figure)));
    ids.push("op_attack_melee");
    ids.push("op_attack_ranged");
    for (const auto& id : ids) {
      test::ok(id.has() && !id->empty() && SOUNDS().get(*id), base::cat(figure, ": ", id.orElse("null"), " is a sound of the list"));
      test::equal(effectAfterEnd(*id), false, base::cat(figure, ": ", id.orElse("null")));
    }
  }
  for (const auto& [id, info] : SOUNDS().entries()) {
    test::equal(effectAfterEnd(id), id == "core_destroyed" || info->group == SoundGroup::ui, id);
  }
  const base::Array<AnnouncerEvent> ends = {AnnouncerEvent::core_destroyed_own, AnnouncerEvent::core_destroyed_enemy, AnnouncerEvent::victory,
                                            AnnouncerEvent::defeat, AnnouncerEvent::draw};
  for (const auto& event : ANNOUNCER_EVENTS().keys()) test::equal(callAfterEnd(event), ends.includes(event), base::str(event));
  for (const auto& occasion : VOICE_COOLDOWN().keys()) test::equal(lineAfterEnd(occasion), occasion == VoiceOccasion::victory, base::str(occasion));
}

}  // namespace
}  // namespace cl::client
