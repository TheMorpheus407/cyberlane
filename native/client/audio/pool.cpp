// Effect voice pool with reserved high-priority slots, group-level caps/gaps and per-target burst merging (pure).

#include "client/audio/pool.h"

namespace cl::client {

VoicePool::VoicePool(double size, base::Opt<double> reserved) : size(size), reserved{reserved.orElse(size >= 8 ? 4 : 0)} {}

void VoicePool::prune(double now) {
  for (double i = voices.length() - 1; i >= 0; i--) {
    if (voices[i]->end <= now) voices.splice(i, 1);
  }
}

/** Decides on a new effect; when it plays, `start` must follow (with any stolen voice stopped). */
PoolDecision VoicePool::decide(double now, std::string id, double priority, base::Ref<PoolRule> rule, base::Opt<std::string> targetKey) {
  prune(now);
  const auto last = lastStart.get(id);
  if (last.has() && (now - *last) * 1000 < rule->gapMs) {
    stats->droppedGap++;
    return base::make<PoolDecisionFalse>({.play = false, .reason = PoolDecisionFalseReason::gap});
  }
  const base::Null<std::string> grp = rule->capGroup;
  if (grp.has() && !grp->empty() && base::truthy(rule->groupGapMs.orElse(0)) && (priority < RESERVED_PRIORITY || rule->strictGap.orElse(false))) {
    const auto glast = lastGroupStart.get(*grp);
    if (glast.has() && (now - *glast) * 1000 < *rule->groupGapMs) {
      stats->droppedGroup++;
      return base::make<PoolDecisionFalse>({.play = false, .reason = PoolDecisionFalseReason::groupGap});
    }
  }
  if (targetKey.has() && !targetKey->empty() && priority < RESERVED_PRIORITY) {
    const auto tlast = lastTargetStart.get(*targetKey);
    if (tlast.has() && (now - *tlast) * 1000 < TARGET_MERGE_MS) {
      stats->droppedTarget++;
      return base::make<PoolDecisionFalse>({.play = false, .reason = PoolDecisionFalseReason::target});
    }
  }
  // Check shared group concurrency cap first (e.g. max 2 drone metal hits across all 3 variants).
  if (grp.has() && !grp->empty() && base::truthy(rule->groupMax.orElse(0))) {
    const auto sameGrp = voices.filter([&](base::Ref<PoolVoice> v) { return v->capGroup == grp; });
    if (sameGrp.length() >= *rule->groupMax) {
      const auto oldest =
          sameGrp.slice(1).reduce([&](base::Ref<PoolVoice> a, base::Ref<PoolVoice> b) { return b->start < a->start ? b : a; }, sameGrp[0]);
      if (oldest->priority > priority) {
        stats->droppedGroup++;
        return base::make<PoolDecisionFalse>({.play = false, .reason = PoolDecisionFalseReason::groupCap});
      }
      return base::make<PoolDecisionTrue>({.play = true, .steal = oldest});
    }
  }
  // Per-sound copy cap.
  const auto same = voices.filter([&](base::Ref<PoolVoice> v) { return v->id == id; });
  if (same.length() >= rule->max) {
    const auto oldest = same.slice(1).reduce([&](base::Ref<PoolVoice> a, base::Ref<PoolVoice> b) { return b->start < a->start ? b : a; }, same[0]);
    if (oldest->priority > priority) {
      stats->droppedCap++;
      return base::make<PoolDecisionFalse>({.play = false, .reason = PoolDecisionFalseReason::cap});
    }
    return base::make<PoolDecisionTrue>({.play = true, .steal = oldest});
  }
  // Routine sounds only use `size - reserved` slots so high-priority threats always have headroom.
  const double cap = priority >= RESERVED_PRIORITY ? size : base::max(1, size - reserved);
  const auto poolSlice =
      priority >= RESERVED_PRIORITY ? voices : voices.filter([&](base::Ref<PoolVoice> v) { return v->priority < RESERVED_PRIORITY; });
  if (voices.length() < size && poolSlice.length() < cap) {
    return base::make<PoolDecisionTrue>({.play = true, .steal = base::none});
  }
  const auto candidates = priority >= RESERVED_PRIORITY ? voices : poolSlice;
  base::Null<base::Ref<PoolVoice>> victim = base::none;
  for (const auto& v : candidates) {
    if (!victim || v->priority < victim->priority || (v->priority == victim->priority && v->start < victim->start)) {
      victim = v;
    }
  }
  if (!victim || victim->priority > priority) {
    stats->droppedFull++;
    return base::make<PoolDecisionFalse>({.play = false, .reason = PoolDecisionFalseReason::full});
  }
  return base::make<PoolDecisionTrue>({.play = true, .steal = victim});
}

/** Registers a started effect (after `decide` returned play: true). Returns its voice key. */
double VoicePool::start(double now, std::string id, double priority, double seconds, base::Null<base::Ref<PoolVoice>> steal,
                        base::Null<std::string> capGroup, base::Opt<std::string> targetKey) {
  if (steal) {
    const double i = voices.indexOf(*steal);
    if (i >= 0) voices.splice(i, 1);
    stats->stolen++;
  }
  const double key = nextKey++;
  voices.push(base::make<PoolVoice>({.key = key, .id = id, .capGroup = capGroup, .priority = priority, .start = now, .end = now + seconds}));
  lastStart.set(id, now);
  if (capGroup.has() && !capGroup->empty()) lastGroupStart.set(*capGroup, now);
  if (targetKey.has() && !targetKey->empty()) {
    lastTargetStart.set(*targetKey, now);
    if (lastTargetStart.size() > 160) lastTargetStart.del(*lastTargetStart.keys().begin());
  }
  stats->played++;
  return key;
}

base::Array<base::Ref<PoolVoice>> VoicePool::playing(double now) {
  prune(now);
  return voices.slice();
}

void VoicePool::clear() {
  voices.setLength(0);
}

}  // namespace cl::client
