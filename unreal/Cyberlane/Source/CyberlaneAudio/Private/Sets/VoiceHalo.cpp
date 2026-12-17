#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, VoiceHalo) {
  Registry.Add(TEXT("voices/halo"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/voices/halo"), ECyberlaneBus::Voice, false});
}
