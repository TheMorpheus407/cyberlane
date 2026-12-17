#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, VoiceLux) {
  Registry.Add(TEXT("voices/lux"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/voices/lux"), ECyberlaneBus::Voice, false});
}
