#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, VoiceHush) {
  Registry.Add(TEXT("voices/hush"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/voices/hush"), ECyberlaneBus::Voice, false});
}
