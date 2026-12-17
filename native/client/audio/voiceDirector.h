// Operative voice lines: who says what on which occasion, cooldowns, cadence and subtitle text (pure).
#pragma once

#include <string>

#include "base/base.h"

namespace cl::client {

/** When an Operative speaks. The figure's bible (docs/characters/<id>.md) names the occasion of each line. */
CL_ENUM(VoiceOccasion, select, matchStart, kill, death, buying, lowIntegrity, skillshotHit, beforeHit, hitTaken, nodeDestroyed, impressed, fogHit,
        victory);

/**
 * The recorded lines of each figure (art/audio/voices/<id>/) by occasion.
 * `select` plays the Operative's signature intro line on portrait selection in the lobby/room;
 * `victory` celebrates a match win with the character's triumphant kill/signature line when available.
 */
base::Record<base::Record<std::string, VoiceOccasion>> VOICE_LINES();

/** Exact subtitle text for every recorded Operative line (from the cast's line sheet). */
base::Record<std::string> VOICE_TEXT();

/** Seconds before the same figure says a line for the same occasion again. */
base::Record<double, VoiceOccasion> VOICE_COOLDOWN();

/**
 * Seconds a figure's line may wait for the speech channel (speechChannel.ts) before it is stale and dropped: a
 * take-down line still fits after the announcer's call on the same kill, a start line after the match start call.
 */
base::Record<double, VoiceOccasion> VOICE_STALE();

/**
 * Whether a figure speaks on this occasion. In play the lines came too often, and a line after taking an
 * enemy Operative down was the one worth keeping. So by default only the take-down line;
 * every other occasion with the setting "More lines".
 */
bool speaksOn(VoiceOccasion occasion, bool moreLines);

struct KillLinesResult {
  double seat;
  VoiceOccasion occasion;
};
CL_FIELDS(KillLinesResult, seat, occasion);

/**
 * The figures' lines when an Operative dies: the killer's take-down line if it killed an enemy Operative; with
 * "More lines" also the victim's line and the own figure's when a teammate made the kill.
 */
base::Array<base::Ref<KillLinesResult>> killLines(double killerSeat, double victimSeat, double mySeat,
                                                  base::Fn<base::Opt<std::string>(double seat)> teamOf, bool moreLines);

struct VoicePriority {
  double own;
  double other;
  double ownMatchStart;
  double victory;
};
CL_FIELDS(VoicePriority, own, other, ownMatchStart, victory);

/** Who speaks: the own Operative's lines outrank everyone else's. */
base::Ref<VoicePriority> VOICE_PRIORITY();

struct VoiceGo {
  std::string line;
  std::string text;
  std::string speaker;
};
CL_FIELDS(VoiceGo, line, text, speaker);

struct VoiceDirectorStats {
  double said;
  double cooldown;
  double missing;
  double yieldedThreat;
  double cadence;
};
CL_FIELDS(VoiceDirectorStats, said, cooldown, missing, yieldedThreat, cadence);

/**
 * Which Operative barks are said at all: cooldowns per figure and occasion, a match-wide cadence for other
 * Operatives' chatter, and quiet for non-urgent barks during critical alerts. When a line is said is the speech
 * channel's (speechChannel.ts): it waits for the line in progress and never cuts it.
 */
class VoiceDirector {
 public:
  /** Minimum global cadence gap between non-priority barks across all Operatives, seconds. */
  const double globalCadence;

 private:
  const base::Map<std::string, double> last;
  double lastGlobalAt = -1e9;
  double threatBusyUntil = 0;

 public:
  const base::Ref<VoiceDirectorStats> stats =
      base::make<VoiceDirectorStats>({.said = 0, .cooldown = 0, .missing = 0, .yieldedThreat = 0, .cadence = 0});

  explicit VoiceDirector(double globalCadence = 0);

  /** Resolves the voice line ID for a figure & occasion, including select/victory reuse of existing cast files. */
  static base::Null<std::string> lineFor(std::string figure, VoiceOccasion occasion);

  static std::string textFor(std::string line);

  /** Informs the voice director that a critical alert/threat sounds until `until` (seconds). */
  void setThreatBusy(double until);

  void reset();

  /** The line the figure says now or as soon as the channel is free, or null if it says nothing. */
  base::Null<base::Ref<VoiceGo>> request(double now, std::string figure, VoiceOccasion occasion, double priority);
};

}  // namespace cl::client
