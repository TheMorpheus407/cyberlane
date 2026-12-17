#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, SfxJungle) {
  Registry.Add(TEXT("sfx/jungle"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/sfx/jungle"), ECyberlaneBus::Sfx, true});
}
