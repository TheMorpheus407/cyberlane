#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, VoiceSudo) {
  Registry.Add(TEXT("voices/sudo"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/voices/sudo"), ECyberlaneBus::Voice, false});
}
