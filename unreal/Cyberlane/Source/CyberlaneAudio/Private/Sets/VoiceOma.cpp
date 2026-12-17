#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, VoiceOma) {
  Registry.Add(TEXT("voices/oma"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/voices/oma"), ECyberlaneBus::Voice, false});
}
