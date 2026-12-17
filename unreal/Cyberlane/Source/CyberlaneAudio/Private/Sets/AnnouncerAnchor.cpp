#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, AnnouncerAnchor) {
  Registry.Add(TEXT("announcer/anchor"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/announcer/anchor"), ECyberlaneBus::Announcer, false});
}
