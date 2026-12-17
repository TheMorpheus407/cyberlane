// Pure pairing of per-Program catalogue steps into sheet rows: selectors (shape, activation, hitRule, modes),
// recharge sources, numeric/scaling step pairs, grouped additions/wrappers, removals, and base-template diffing.
#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/characterModel.h"
#include "sim/programs/types.h"
#include "sim/shop/types.h"

namespace cl::client {

struct EffectGroup;

struct StepPair {
  std::string rowKey;
  std::string pairKey;
  std::string label;
  sim::StepKind kind;
  std::string block;
  std::string path;
  std::string field;
  std::string current;
  base::Null<std::string> next;
  base::Null<std::string> resolved;
  base::Null<std::string> resolvedNext;
  base::Null<base::Ref<PricedSpellOffer>> up;
  base::Null<base::Ref<PricedSpellOffer>> down;
  bool uninvested;
  base::Array<base::Ref<StepPair>> activeScaling;
  base::Array<base::Ref<StepPair>> availableScaling;
};
CL_FIELDS(StepPair, rowKey, pairKey, label, kind, block, path, field, current, next, resolved, resolvedNext, up, down, uninvested, activeScaling,
          availableScaling);

CL_ENUM(SelectorBucketKind, shape, activation, hitRule, mode);

struct SelectorBucket {
  std::string selectorKey;
  SelectorBucketKind kind;
  std::string path;
  std::string label;
  std::string current;
  base::Json currentBlock;
  base::Array<base::Ref<PricedSpellOffer>> options;
};
CL_FIELDS(SelectorBucket, selectorKey, kind, path, label, current, currentBlock, options);

struct RechargeSourceEntry {
  std::string block;
  std::string path;
  std::string label;
  base::Null<base::Ref<StepPair>> step;
  base::Null<base::Ref<PricedSpellOffer>> remove;
};
CL_FIELDS(RechargeSourceEntry, block, path, label, step, remove);

struct PairedProgram {
  base::Array<base::Ref<SelectorBucket>> selectors;
  base::Array<base::Ref<RechargeSourceEntry>> rechargeSources;
  base::Array<base::Ref<PricedSpellOffer>> rechargeAdditions;
  base::Array<base::Ref<StepPair>> activePairs;
  base::Array<base::Ref<EffectGroup>> effects;
  base::Array<base::Ref<StepPair>> uninvestedScaling;
  base::Array<base::Ref<PricedSpellOffer>> additions;
  base::Array<base::Ref<PricedSpellOffer>> removals;
  base::Null<base::Ref<StepPair>> primary;
  base::Null<base::Ref<PricedSpellOffer>> headerUp;
  base::Null<base::Ref<PricedSpellOffer>> headerDown;
  bool headerDownSells;
  bool atBase;
  double investedLevel;
};
CL_FIELDS(PairedProgram, selectors, rechargeSources, rechargeAdditions, activePairs, effects, uninvestedScaling, additions, removals, primary,
          headerUp, headerDown, headerDownSells, atBase, investedLevel);

base::Ref<PairedProgram> pairProgramSteps(std::string programId, base::Array<base::Ref<PricedSpellOffer>> upgrades,
                                          base::Null<base::Ref<PricedSpellOffer>> remove, base::Ref<sim::ProgramDef> spell,
                                          base::Array<base::Ref<sim::ProgramValueView>> values = {});

}  // namespace cl::client
