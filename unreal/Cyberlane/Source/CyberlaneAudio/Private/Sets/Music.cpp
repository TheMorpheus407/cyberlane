#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, Music) {
  Registry.Add(TEXT("music"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/music"), ECyberlaneBus::Music, true});
}
