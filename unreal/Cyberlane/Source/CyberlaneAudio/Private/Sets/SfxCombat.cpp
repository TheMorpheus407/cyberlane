#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, SfxCombat) {
  Registry.Add(TEXT("sfx/combat"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/sfx/combat"), ECyberlaneBus::Sfx, true});
}
