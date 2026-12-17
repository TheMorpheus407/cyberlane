#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, VoiceVolty) {
  Registry.Add(TEXT("voices/volty"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/voices/volty"), ECyberlaneBus::Voice, false});
}
