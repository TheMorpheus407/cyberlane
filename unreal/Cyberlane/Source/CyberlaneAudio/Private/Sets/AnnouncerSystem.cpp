#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, AnnouncerSystem) {
  Registry.Add(TEXT("announcer/system"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/announcer/system"), ECyberlaneBus::Announcer, false});
}
