#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, VoiceMvp) {
  Registry.Add(TEXT("voices/mvp"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/voices/mvp"), ECyberlaneBus::Voice, false});
}
