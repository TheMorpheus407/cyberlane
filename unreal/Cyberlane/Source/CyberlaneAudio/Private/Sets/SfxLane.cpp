#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, SfxLane) {
  Registry.Add(TEXT("sfx/lane"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/sfx/lane"), ECyberlaneBus::Sfx, true});
}
