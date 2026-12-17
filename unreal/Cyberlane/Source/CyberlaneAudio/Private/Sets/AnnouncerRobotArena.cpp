#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, AnnouncerRobotArena) {
  Registry.Add(TEXT("announcer/robot_arena"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/announcer/robot_arena"), ECyberlaneBus::Announcer, false});
}
