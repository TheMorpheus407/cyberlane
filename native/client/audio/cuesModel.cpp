// Accessibility visual equivalents for sound: 2-line <=40-char subtitles, persistent threat badges, fog-safe edge cues (pure).
#include "client/audio/cuesModel.h"

#include "base/inexact.h"

namespace cl::client {

static base::Record<TransientItem, EdgeDirection> edgeSlots();

static base::Record<TransientItem, EdgeDirection> edgeSlots() {
  static thread_local const base::Record<TransientItem, EdgeDirection> value = {
      {EdgeDirection::center, TransientItem::upperCues}, {EdgeDirection::top, TransientItem::upperCues},
      {EdgeDirection::bottom, TransientItem::lowerCues}, {EdgeDirection::left, TransientItem::leftCues},
      {EdgeDirection::right, TransientItem::rightCues},
  };
  return value;
}

base::Array<EdgeSlot> edgeCueSlots() {
  static thread_local const auto value = base::Set<EdgeSlot>::from(edgeSlots().values()).values().toArray();
  return value;
}

/**
 * Word-wraps subtitle text into at most 2 lines of at most 40 characters each.
 * Truncates cleanly with an ellipsis only if a very long voice line exceeds 2x40 characters.
 */
base::Array<std::string> wrapSubtitle(std::string text, double maxChars, double maxLines) {
  const auto clean = base::RegExp(R"(\s+)", "g").replace(base::trim(text), " ");
  if (clean.empty()) return {};
  const auto words = base::split(clean, " ");
  const base::Array<std::string> lines;
  std::string cur = "";
  for (double i = 0; i < words.length(); i++) {
    const auto w = words[i];
    const auto next = !cur.empty() ? base::cat(cur, " ", w) : w;
    if (base::length(next) <= maxChars) {
      cur = next;
    } else if (lines.length() + 1 < maxLines) {
      if (!cur.empty()) lines.push(cur);
      cur = base::slice(w, 0, maxChars);
    } else {
      // Final line: append ellipsis if truncated
      const auto trimmed = base::length(cur) >= maxChars ? base::slice(cur, 0, maxChars - 1) : cur;
      cur = base::cat(base::RegExp(R"([.,;:\s]+$)").replace(trimmed, ""), "…");
      break;
    }
  }
  if (!cur.empty()) lines.push(cur);
  return lines.slice(0, maxLines);
}

/**
 * Computes screen-edge direction for a visible/public threat relative to the camera focus.
 * Strictly returns `"center"` when `source` is null (hidden in fog) so unseen attackers are NEVER leaked.
 */
EdgeDirection cueDirection(base::Null<base::Ref<CueDirectionSource>> source, double listenX, double listenY) {
  if (!source) return EdgeDirection::center;
  const double dx = source->x - listenX;
  const double dy = source->y - listenY;
  if (base::inexact::hypot(dx, dy) < 2.5) return EdgeDirection::center;
  if (base::abs(dx) >= base::abs(dy)) return dx < 0 ? EdgeDirection::left : EdgeDirection::right;
  return dy < 0 ? EdgeDirection::top : EdgeDirection::bottom;
}

/** Adds a subtitle entry (works completely independently of master/speech volume or mute). */
void AudioCuesModel::pushSubtitle(double now, std::string speaker, std::string text, PushSubtitleKind kind, double durationSec) {
  const auto lines = wrapSubtitle(text);
  if (lines.length() == 0) return;
  const double dur = base::max(1.8, base::min(6.0, durationSec + 0.65));
  // Keep subtitle stack clean: only one active entry per kind so announcer calls never stack awkwardly.
  for (double i = subs.length() - 1; i >= 0; i--) {
    if (subs[i]->kind == *base::enumFrom<SubtitleEntryKind>(base::str(kind)) || kind == PushSubtitleKind::announcer) subs.splice(i, 1);
  }
  subs.push(base::make<SubtitleEntry>(
      {.id = nextId++, .speaker = speaker, .lines = lines, .kind = *base::enumFrom<SubtitleEntryKind>(base::str(kind)), .expiresAt = now + dur}));
  while (subs.length() > 2) subs.shift();
}

/** Adds a brief directional edge cue; pass `source: null` whenever the threat came from fog/unseen. */
void AudioCuesModel::pushEdgeCue(double now, base::Null<base::Ref<PushEdgeCueSource>> source, double listenX, double listenY, std::string label,
                                 EdgeCueSeverity severity, double durationSec) {
  const auto direction =
      cueDirection(source ? base::Null<base::Ref<CueDirectionSource>>(base::make<CueDirectionSource>({.x = source->x, .y = source->y})) : base::none,
                   listenX, listenY);
  // Replace existing cue in the same direction+label to avoid stacking duplicates.
  const auto existing = edges.find([&](base::Ref<EdgeCue> e) { return e->direction == direction && e->label == label; });
  if (existing) {
    existing->expiresAt = base::max(existing->expiresAt, now + durationSec);
    return;
  }
  edges.push(base::make<EdgeCue>({.id = nextId++, .direction = direction, .label = label, .severity = severity, .expiresAt = now + durationSec}));
  if (edges.length() > 6) edges.shift();
}

/** Updates persistent HUD threat indicators from current match state. */
void AudioCuesModel::setThreats(base::Ref<SetThreatsState> state) {
  const base::Array<base::Ref<ThreatBadge>> out;
  if (state->structureLock)
    out.push(base::make<ThreatBadge>({.id = ThreatBadgeId::structure_lock, .label = "STRUCTURE LOCK", .severity = ThreatBadgeSeverity::danger}));
  if (state->hardControl.has())
    out.push(base::make<ThreatBadge>({.id = ThreatBadgeId::hard_control,
                                      .label = *state->hardControl == SetThreatsStateHardControl::stunned ? "STUNNED" : "ROOTED",
                                      .severity = ThreatBadgeSeverity::danger}));
  if (state->coreUnderFire)
    out.push(base::make<ThreatBadge>({.id = ThreatBadgeId::core_under_fire, .label = "CORE UNDER FIRE", .severity = ThreatBadgeSeverity::danger}));
  else if (state->coreExposed)
    out.push(base::make<ThreatBadge>({.id = ThreatBadgeId::core_exposed, .label = "CORE EXPOSED", .severity = ThreatBadgeSeverity::warn}));
  badges = out;
}

base::Ref<SnapshotResult> AudioCuesModel::snapshot(double now) {
  for (double i = subs.length() - 1; i >= 0; i--)
    if (subs[i]->expiresAt <= now) subs.splice(i, 1);
  for (double i = edges.length() - 1; i >= 0; i--)
    if (edges[i]->expiresAt <= now) edges.splice(i, 1);
  return base::make<SnapshotResult>({.subtitles = subs.slice(), .badges = badges.slice(), .edges = edges.slice()});
}

base::Ref<AudioCuePresentation> AudioCuesModel::presentation(double now, base::Ref<PresentationSettings> settings) {
  const auto snap = snapshot(now);
  const base::Map<EdgeSlot, base::Array<base::Ref<EdgeCue>>> edges;
  if (settings->visualCues) {
    for (const auto& edge : snap->edges) {
      const auto slot = edgeSlots()[edge->direction];
      const auto group = edges.get(slot);
      if (group)
        group->push(edge);
      else
        edges.set(slot, {edge});
    }
  }
  return base::make<AudioCuePresentation>({.subtitles = settings->subtitles ? snap->subtitles : base::Array<base::Ref<SubtitleEntry>>{},
                                           .badges = settings->visualCues ? snap->badges : base::Array<base::Ref<ThreatBadge>>{},
                                           .edges = edges,
                                           .scale = settings->subtitleScale});
}

void AudioCuesModel::clear() {
  subs.setLength(0);
  edges.setLength(0);
  badges = {};
}

/** Clears combat threat badges & edge cues (e.g. when match ends) while keeping end-screen subtitles. */
void AudioCuesModel::clearCombatCues() {
  edges.setLength(0);
  badges = {};
}

}  // namespace cl::client
