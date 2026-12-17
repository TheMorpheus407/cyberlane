#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, AnnouncerRobotMascot) {
  Registry.Add(TEXT("announcer/robot_mascot"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/announcer/robot_mascot"), ECyberlaneBus::Announcer, false});
}
