#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, SfxStructures) {
  Registry.Add(TEXT("sfx/structures"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/sfx/structures"), ECyberlaneBus::Sfx, true});
}
