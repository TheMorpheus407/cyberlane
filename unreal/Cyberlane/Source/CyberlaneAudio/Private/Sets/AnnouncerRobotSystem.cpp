#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, AnnouncerRobotSystem) {
  Registry.Add(TEXT("announcer/robot_system"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/announcer/robot_system"), ECyberlaneBus::Announcer, false});
}
