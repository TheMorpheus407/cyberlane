// Pure grouping of per-Program step pairs into expandable Effect rows with per-value stat scaling.
// Driven generically from @cyberlane/sim BLOCKS and catalogue step paths/fields so future effects and scaling stats appear automatically.
#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/characterModel.h"

namespace cl::client {

struct SelectorBucket;
struct StepPair;

struct EffectGroup {
  std::string effectKey;
  std::string path;
  std::string block;
  std::string label;
  base::Null<base::Ref<StepPair>> primary;
  base::Null<base::Ref<PricedSpellOffer>> headerUp;
  base::Null<base::Ref<PricedSpellOffer>> headerDown;
  bool headerDownRemoves;
  std::string summaryText;
  base::Array<base::Ref<SelectorBucket>> selectors;
  base::Array<base::Ref<StepPair>> params;
  base::Array<base::Ref<StepPair>> orphanScaling;
  base::Null<base::Ref<PricedSpellOffer>> remove;
};
CL_FIELDS(EffectGroup, effectKey, path, block, label, primary, headerUp, headerDown, headerDownRemoves, summaryText, selectors, params, orphanScaling,
          remove);

struct GroupedProgramSteps {
  base::Array<base::Ref<SelectorBucket>> programSelectors;
  base::Array<base::Ref<StepPair>> programActive;
  base::Array<base::Ref<StepPair>> programTuning;
  base::Array<base::Ref<PricedSpellOffer>> programRemovals;
  base::Array<base::Ref<EffectGroup>> effects;
};
CL_FIELDS(GroupedProgramSteps, programSelectors, programActive, programTuning, programRemovals, effects);

bool isZeroValue(std::string before);

/** Attaches every scaling pair to its owning parameter pair and groups effect-path steps into expandable EffectGroups. */
base::Ref<GroupedProgramSteps> groupProgramEffects(std::string programId, base::Array<base::Ref<StepPair>> nonRechargePairs,
                                                   base::Array<base::Ref<SelectorBucket>> allSelectors,
                                                   base::Array<base::Ref<PricedSpellOffer>> removals);

}  // namespace cl::client
