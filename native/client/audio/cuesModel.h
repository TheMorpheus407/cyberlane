// Accessibility visual equivalents for sound: 2-line <=40-char subtitles, persistent threat badges, fog-safe edge cues (pure).
#pragma once

#include <string>

#include "base/base.h"
#include "client/audio/settingsModel.h"
#include "client/game/hud/transientLayoutModel.h"

namespace cl::client {

CL_ENUM(ThreatBadgeId, structure_lock, core_under_fire, core_exposed, hard_control);

CL_ENUM(ThreatBadgeSeverity, danger, warn);

struct ThreatBadge {
  ThreatBadgeId id;
  std::string label;
  ThreatBadgeSeverity severity;
};
CL_FIELDS(ThreatBadge, id, label, severity);

CL_ENUM(EdgeDirection, left, right, top, bottom, center);

CL_ENUM(EdgeCueSeverity, danger, warn, objective);

struct EdgeCue {
  double id;
  EdgeDirection direction;
  std::string label;
  EdgeCueSeverity severity;
  double expiresAt;
};
CL_FIELDS(EdgeCue, id, direction, label, severity, expiresAt);

CL_ENUM(SubtitleEntryKind, announcer, voice);

struct SubtitleEntry {
  double id;
  std::string speaker;
  base::Array<std::string> lines;
  SubtitleEntryKind kind;
  double expiresAt;
};
CL_FIELDS(SubtitleEntry, id, speaker, lines, kind, expiresAt);

using EdgeSlot = TransientItem;
base::Array<EdgeSlot> edgeCueSlots();

struct AudioCuePresentation {
  base::Array<base::Ref<SubtitleEntry>> subtitles;
  base::Array<base::Ref<ThreatBadge>> badges;
  base::Map<EdgeSlot, base::Array<base::Ref<EdgeCue>>> edges;
  SubtitleScale scale;
};
CL_FIELDS(AudioCuePresentation, subtitles, badges, edges, scale);

inline constexpr double SUBTITLE_MAX_CHARS = 40;
inline constexpr double SUBTITLE_MAX_LINES = 2;

/**
 * Word-wraps subtitle text into at most 2 lines of at most 40 characters each.
 * Truncates cleanly with an ellipsis only if a very long voice line exceeds 2x40 characters.
 */
base::Array<std::string> wrapSubtitle(std::string text, double maxChars = SUBTITLE_MAX_CHARS, double maxLines = SUBTITLE_MAX_LINES);

struct CueDirectionSource {
  double x;
  double y;
};
CL_FIELDS(CueDirectionSource, x, y);

/**
 * Computes screen-edge direction for a visible/public threat relative to the camera focus.
 * Strictly returns `"center"` when `source` is null (hidden in fog) so unseen attackers are NEVER leaked.
 */
EdgeDirection cueDirection(base::Null<base::Ref<CueDirectionSource>> source, double listenX, double listenY);

CL_ENUM(PushSubtitleKind, announcer, voice);

struct PushEdgeCueSource {
  double x;
  double y;
};
CL_FIELDS(PushEdgeCueSource, x, y);

CL_ENUM(SetThreatsStateHardControl, stunned, rooted);

struct SetThreatsState {
  bool structureLock;
  bool coreUnderFire;
  bool coreExposed;
  base::Null<SetThreatsStateHardControl> hardControl;
};
CL_FIELDS(SetThreatsState, structureLock, coreUnderFire, coreExposed, hardControl);

struct SnapshotResult {
  base::Array<base::Ref<SubtitleEntry>> subtitles;
  base::Array<base::Ref<ThreatBadge>> badges;
  base::Array<base::Ref<EdgeCue>> edges;
};
CL_FIELDS(SnapshotResult, subtitles, badges, edges);

struct PresentationSettings {
  bool subtitles;
  bool visualCues;
  SubtitleScale subtitleScale;
};
CL_FIELDS(PresentationSettings, subtitles, visualCues, subtitleScale);

class AudioCuesModel {
 private:
  double nextId = 1;
  const base::Array<base::Ref<SubtitleEntry>> subs;
  const base::Array<base::Ref<EdgeCue>> edges;
  base::Array<base::Ref<ThreatBadge>> badges;

 public:
  /** Adds a subtitle entry (works completely independently of master/speech volume or mute). */
  void pushSubtitle(double now, std::string speaker, std::string text, PushSubtitleKind kind, double durationSec);

  /** Adds a brief directional edge cue; pass `source: null` whenever the threat came from fog/unseen. */
  void pushEdgeCue(double now, base::Null<base::Ref<PushEdgeCueSource>> source, double listenX, double listenY, std::string label,
                   EdgeCueSeverity severity, double durationSec = 1.6);

  /** Updates persistent HUD threat indicators from current match state. */
  void setThreats(base::Ref<SetThreatsState> state);

  base::Ref<SnapshotResult> snapshot(double now);

  base::Ref<AudioCuePresentation> presentation(double now, base::Ref<PresentationSettings> settings);

  void clear();

  /** Clears combat threat badges & edge cues (e.g. when match ends) while keeping end-screen subtitles. */
  void clearCombatCues();
};

}  // namespace cl::client
