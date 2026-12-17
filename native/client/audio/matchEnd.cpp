// What still sounds once the match is decided (pure). Without it the own attack's sound fired on after the
// victory. The server sends the deciding view and stops; the client went on predicting the own
// Operative's basic attack on its own clock, and every predicted release started the attack sound again. From the
// deciding view on, nothing of the fight starts (no effect of its groups, no loop, no figure line, no announcer call);
// what belongs to the end plays: the Core's fall, the announcer's result, the interface and the winner's line.

#include "client/audio/matchEnd.h"

#include "client/audio/soundMap.h"

namespace cl::client {

static base::Set<std::string> END_EFFECTS();
static base::Set<AnnouncerEvent> END_CALLS();

static base::Set<std::string> END_EFFECTS() {
  static thread_local const base::Set<std::string> value = {"core_destroyed"};
  return value;
}

static base::Set<AnnouncerEvent> END_CALLS() {
  static thread_local const base::Set<AnnouncerEvent> value = {AnnouncerEvent::core_destroyed_own, AnnouncerEvent::core_destroyed_enemy,
                                                               AnnouncerEvent::victory, AnnouncerEvent::defeat, AnnouncerEvent::draw};
  return value;
}

/** The own Operative still fights: it is online and no view has named a winner. */
bool stillFighting(bool alive, base::Null<std::string> winner) {
  return alive && winner == base::none;
}

bool effectAfterEnd(std::string id) {
  return END_EFFECTS().has(id) || [&] {
    const auto sound = SOUNDS().get(id);
    return sound.has() && (*sound)->group == SoundGroup::ui;
  }();
}

bool callAfterEnd(AnnouncerEvent event) {
  return END_CALLS().has(event);
}

bool lineAfterEnd(VoiceOccasion occasion) {
  return occasion == VoiceOccasion::victory;
}

}  // namespace cl::client
