// Effect voice pool with reserved high-priority slots, group-level caps/gaps and per-target burst merging (pure).
#pragma once

#include <string>

#include "base/base.h"

namespace cl::client {

struct PoolRule {
  /** Copies of this sound id playing at once. */
  double max;
  /** Least time between two starts of this sound id, ms. */
  double gapMs;
  /** Optional shared cap/gap group (e.g. drone_hit_metal_01..03 sharing one wave cap). */
  base::Opt<std::string> capGroup = base::none;
  base::Opt<double> groupMax = base::none;
  base::Opt<double> groupGapMs = base::none;
  /** Enforce `groupGapMs` even when priority >= RESERVED_PRIORITY (rate-limits incoming-damage bursts). */
  base::Opt<bool> strictGap = base::none;
};
CL_FIELDS(PoolRule, max, gapMs, capGroup, groupMax, groupGapMs, strictGap);

struct PoolVoice {
  double key;
  std::string id;
  base::Null<std::string> capGroup;
  double priority;
  double start;
  double end;
};
CL_FIELDS(PoolVoice, key, id, capGroup, priority, start, end);

struct PoolDecisionTrue {
  bool play = true;
  base::Null<base::Ref<PoolVoice>> steal;
};
CL_FIELDS(PoolDecisionTrue, play, steal);
CL_TAG(PoolDecisionTrue, play);

CL_ENUM(PoolDecisionFalseReason, cap, gap, groupCap, groupGap, target, full);
struct PoolDecisionFalse {
  bool play = false;
  PoolDecisionFalseReason reason;
};
CL_FIELDS(PoolDecisionFalse, play, reason);
CL_TAG(PoolDecisionFalse, play);

using PoolDecision = base::Union<PoolDecisionTrue, PoolDecisionFalse>;

/** Priority threshold that can use the reserved threat/protected slots of the pool. */
inline constexpr double RESERVED_PRIORITY = 8;
/** Minimum window (ms) before the same sound group triggers again on the exact same target entity. */
inline constexpr double TARGET_MERGE_MS = 85;

struct VoicePoolStats {
  double played;
  double stolen;
  double droppedFull;
  double droppedCap;
  double droppedGap;
  double droppedGroup;
  double droppedTarget;
};
CL_FIELDS(VoicePoolStats, played, stolen, droppedFull, droppedCap, droppedGap, droppedGroup, droppedTarget);

/**
 * Decides which effects play when simultaneous events exceed pool capacity.
 * Reserves `reserved` slots (default 4 when size >= 8) exclusively for priority >= RESERVED_PRIORITY
 * so critical alerts and private confirmations can never be starved by routine combat noise.
 */
class VoicePool {
 public:
  const double size;
  const double reserved;

 private:
  const base::Array<base::Ref<PoolVoice>> voices{};
  const base::Map<std::string, double> lastStart{};
  const base::Map<std::string, double> lastGroupStart{};
  const base::Map<std::string, double> lastTargetStart{};
  double nextKey = 1;

 public:
  const base::Ref<VoicePoolStats> stats = base::make<VoicePoolStats>({
      .played = 0,
      .stolen = 0,
      .droppedFull = 0,
      .droppedCap = 0,
      .droppedGap = 0,
      .droppedGroup = 0,
      .droppedTarget = 0,
  });

  explicit VoicePool(double size, base::Opt<double> reserved = base::none);

 private:
  void prune(double now);

 public:
  /** Decides on a new effect; when it plays, `start` must follow (with any stolen voice stopped). */
  PoolDecision decide(double now, std::string id, double priority, base::Ref<PoolRule> rule, base::Opt<std::string> targetKey = base::none);

  /** Registers a started effect (after `decide` returned play: true). Returns its voice key. */
  double start(double now, std::string id, double priority, double seconds, base::Null<base::Ref<PoolVoice>> steal,
               base::Null<std::string> capGroup = base::none, base::Opt<std::string> targetKey = base::none);

  base::Array<base::Ref<PoolVoice>> playing(double now);
  void clear();
};

}  // namespace cl::client
