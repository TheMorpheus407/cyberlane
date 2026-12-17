#include "CyberlaneSoundSetRegistry.h"

CYBERLANE_REGISTER(SoundSet, VoiceAfk) {
  Registry.Add(TEXT("voices/afk"), FCyberlaneSoundSetEntry{TEXT("/Game/Audio/voices/afk"), ECyberlaneBus::Voice, false});
}
