#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, SfxPrograms) {
  Registry.Add(TEXT("sfx/programs"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/sfx/programs"), ECyberlaneBus::Sfx, true});
}
