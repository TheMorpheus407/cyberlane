// What still sounds once the match is decided (pure). Without it the own attack's sound fired on after the
// victory. The server sends the deciding view and stops; the client went on predicting the own
// Operative's basic attack on its own clock, and every predicted release started the attack sound again. From the
// deciding view on, nothing of the fight starts (no effect of its groups, no loop, no figure line, no announcer call);
// what belongs to the end plays: the Core's fall, the announcer's result, the interface and the winner's line.

#pragma once

#include <string>

#include "base/base.h"
#include "client/audio/announcerModel.h"
#include "client/audio/voiceDirector.h"

namespace cl::client {

/** The own Operative still fights: it is online and no view has named a winner. */
bool stillFighting(bool alive, base::Null<std::string> winner);

bool effectAfterEnd(std::string id);

bool callAfterEnd(AnnouncerEvent event);

bool lineAfterEnd(VoiceOccasion occasion);

}  // namespace cl::client
