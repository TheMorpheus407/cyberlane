#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, SfxAmbience) {
  Registry.Add(TEXT("sfx/ambience"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/sfx/ambience"), ECyberlaneBus::Bed, true});
}
