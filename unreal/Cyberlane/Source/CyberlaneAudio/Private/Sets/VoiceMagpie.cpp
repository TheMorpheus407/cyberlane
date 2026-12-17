#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, VoiceMagpie) {
  Registry.Add(TEXT("voices/magpie"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/voices/magpie"), ECyberlaneBus::Voice, false});
}
