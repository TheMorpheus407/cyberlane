#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, VoiceOpal) {
  Registry.Add(TEXT("voices/opal"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/voices/opal"), ECyberlaneBus::Voice, false});
}
