#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, AnnouncerStadium) {
  Registry.Add(TEXT("announcer/stadium"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/announcer/stadium"), ECyberlaneBus::Announcer, false});
}
