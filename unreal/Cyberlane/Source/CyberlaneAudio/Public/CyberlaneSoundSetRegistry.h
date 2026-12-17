/** Sound set registry and mixer buses from docs/unreal/modules/Audio.md §3. Browser files: none. */
#pragma once
#include "CoreMinimal.h"
#include "CyberlaneRegistry.h"

/** The six main buses match cl::view::Bus numerically. The four sub-buses equal cl::view::SubBus plus 5. */
enum class ECyberlaneBus : uint8 {
  /** Parent bus for own-cast and incoming sounds. */
  Protected,
  /** Sound effects bus and parent of crowd and ambient sounds. */
  Sfx,
  /** Bus for beds. */
  Bed,
  /** Bus for music. */
  Music,
  /** Bus for announcer lines. */
  Announcer,
  /** Bus for figure voices. */
  Voice,
  /** Protected sub-bus for own casts. */
  OwnCast,
  /** Protected sub-bus for incoming sounds. */
  Incoming,
  /** Sound effects sub-bus for the crowd. */
  Crowd,
  /** Sound effects sub-bus for ambience. */
  Ambient
};

/** The sounds of one subject: a figure's voice, the interface, the announcer (Sets/<Name>.cpp). */
struct FCyberlaneSoundSetEntry {
  /** Content directory of the set's imported sounds below /Game/Audio, without a trailing slash. */
  FString Path;

  /** Bus for a sound when the view names none, as with lines, music, beds and stingers. */
  ECyberlaneBus DefaultBus = ECyberlaneBus::Sfx;

  /** True loads the set every match. False loads it only for the chosen announcer voice or a figure on the roster. */
  bool bPreloadWithMatch = true;
};

/** Sound sets keyed by set id. */
using FCyberlaneSoundSetRegistry = TCyberlaneRegistry<FCyberlaneSoundSetEntry>;

/** Access to the registered sound sets. */
CYBERLANE_DECLARE_REGISTRY(CYBERLANEAUDIO_API, SoundSet)
