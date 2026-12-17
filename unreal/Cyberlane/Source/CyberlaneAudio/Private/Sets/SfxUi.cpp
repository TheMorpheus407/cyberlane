#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, SfxUi) {
  Registry.Add(TEXT("sfx/ui"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/sfx/ui"), ECyberlaneBus::Protected, true});
}
