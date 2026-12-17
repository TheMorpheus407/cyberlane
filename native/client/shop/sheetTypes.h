// Shared view-model and UI-state types for the character-sheet shop (pure, no DOM).
#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/characterModel.h"
#include "client/shop/sheetCopy.h"
#include "client/shop/sheetPairs.h"
#include "sim/programs/types.h"

namespace cl::client {

CL_ENUM(SheetUiStateFamilyFilter, damage, control, protection, mobility, vision, summons, signature, conditions, other, all);

struct SheetUiState {
  std::string query;
  base::Set<std::string> collapsedGroups;
  base::Set<std::string> expandedPrograms;
  base::Set<std::string> expandedEffects;
  base::Set<std::string> openParamScaling;
  base::Map<std::string, std::string> scalingQueries;
  base::Null<double> openStarterSlot;
  base::Set<std::string> openAddEffects;
  base::Set<std::string> openAddScaling;
  base::Set<std::string> openSelectors;
  base::Set<std::string> openRechargeAdd;
  bool addPassiveOpen;
  base::Map<std::string, SheetUiStateFamilyFilter> familyFilter;
};
CL_FIELDS(SheetUiState, query, collapsedGroups, expandedPrograms, expandedEffects, openParamScaling, scalingQueries, openStarterSlot, openAddEffects,
          openAddScaling, openSelectors, openRechargeAdd, addPassiveOpen, familyFilter);

base::Ref<SheetUiState> createSheetUiState();

struct PipsView {
  double total;
  double filled;
  double tier;
};
CL_FIELDS(PipsView, total, filled, tier);

CL_ENUM(RowNoticeFeedbackKind, buy, sell);

struct RowNoticeFeedback {
  RowNoticeFeedbackKind kind;
  std::string text;
};
CL_FIELDS(RowNoticeFeedback, kind, text);

struct RowNotice {
  base::Null<base::Ref<RowNoticeFeedback>> feedback;
  base::Null<std::string> error;
};
CL_FIELDS(RowNotice, feedback, error);

CL_ENUM(InspectorDataSide, body, right);

struct InspectorData {
  std::string title;
  std::string badge;
  std::string summary;
  std::string counterplay;
  InspectorDataSide side;
};
CL_FIELDS(InspectorData, title, badge, summary, counterplay, side);

struct StatRowView {
  std::string rowKey;
  std::string id;
  std::string label;
  std::string unit;
  std::string group;
  double level;
  double maxLevel;
  base::Ref<PipsView> pips;
  std::string currentText;
  base::Null<std::string> nextText;
  std::string detail;
  std::string summary;
  std::string counterplay;
  base::Null<std::string> rowHint;
  base::Null<base::Ref<PricedOffer>> up;
  base::Null<base::Ref<PricedOffer>> down;
  base::Ref<RowNotice> notice;
};
CL_FIELDS(StatRowView, rowKey, id, label, unit, group, level, maxLevel, pips, currentText, nextText, detail, summary, counterplay, rowHint, up, down,
          notice);

struct BodyGroupView {
  std::string id;
  std::string rowKey;
  std::string label;
  bool collapsed;
  base::Array<base::Ref<StatRowView>> rows;
};
CL_FIELDS(BodyGroupView, id, rowKey, label, collapsed, rows);

template <typename T>
struct FamilyGroupView {
  ShopFamily id;
  std::string label;
  std::string shortLabel;
  base::Array<T> items;

  friend void clEachField(auto&& object, auto&& visit)
    requires std::same_as<std::remove_cvref_t<decltype(object)>, FamilyGroupView>
  {
    CL_FOR_EACH(CL_FIELD_VISIT, id, label, shortLabel, items)
  }
};

struct StarterChoiceView {
  std::string rowKey;
  base::Ref<PricedStarterOffer> offer;
  ShopFamily family;
  std::string summary;
  std::string counterplay;
  base::Null<std::string> mainBlock;
  base::Opt<double> slotIndex = base::none;
  base::Ref<RowNotice> notice;
};
CL_FIELDS(StarterChoiceView, rowKey, offer, family, summary, counterplay, mainBlock, slotIndex, notice);

struct ProgramStepRowView;

struct ProgramStepRowViewScalingGroups {
  std::string label;
  base::Array<base::Ref<ProgramStepRowView>> items;
};
CL_FIELDS(ProgramStepRowViewScalingGroups, label, items);

struct ProgramStepRowView {
  std::string rowKey;
  base::Ref<StepPair> pair;
  base::Ref<CopyInfo> copy;
  base::Ref<RowNotice> notice;
  base::Array<base::Ref<ProgramStepRowView>> activeScaling;
  base::Array<base::Ref<ProgramStepRowView>> availableScaling;
  base::Array<base::Ref<ProgramStepRowViewScalingGroups>> scalingGroups;
  std::string scalingQuery;
  bool scalingOpen;
  std::string scalingRowKey;
};
CL_FIELDS(ProgramStepRowView, rowKey, pair, copy, notice, activeScaling, availableScaling, scalingGroups, scalingQuery, scalingOpen, scalingRowKey);

struct ProgramSelectorView;

struct EffectRowView {
  std::string rowKey;
  std::string effectKey;
  std::string path;
  std::string block;
  std::string label;
  std::string summaryText;
  bool expanded;
  base::Null<base::Ref<PricedSpellOffer>> headerUp;
  base::Null<base::Ref<PricedSpellOffer>> headerDown;
  bool headerDownRemoves;
  base::Null<base::Ref<PricedSpellOffer>> remove;
  base::Array<base::Ref<ProgramSelectorView>> selectors;
  base::Array<base::Ref<ProgramStepRowView>> params;
  base::Array<base::Ref<ProgramStepRowView>> orphanScaling;
  bool orphanOpen;
  std::string orphanRowKey;
  base::Ref<CopyInfo> copy;
  base::Ref<RowNotice> notice;
};
CL_FIELDS(EffectRowView, rowKey, effectKey, path, block, label, summaryText, expanded, headerUp, headerDown, headerDownRemoves, remove, selectors,
          params, orphanScaling, orphanOpen, orphanRowKey, copy, notice);

struct BlockRemoveRowView {
  std::string rowKey;
  base::Ref<PricedSpellOffer> offer;
  base::Ref<CopyInfo> copy;
  base::Ref<RowNotice> notice;
};
CL_FIELDS(BlockRemoveRowView, rowKey, offer, copy, notice);

struct BlockAddRowView {
  std::string rowKey;
  base::Ref<PricedSpellOffer> offer;
  ShopFamily family;
  base::Ref<CopyInfo> copy;
  base::Ref<RowNotice> notice;
};
CL_FIELDS(BlockAddRowView, rowKey, offer, family, copy, notice);

struct SelectorOptionView {
  std::string rowKey;
  std::string label;
  std::string block;
  base::Ref<PricedSpellOffer> offer;
  base::Ref<CopyInfo> copy;
  base::Ref<RowNotice> notice;
};
CL_FIELDS(SelectorOptionView, rowKey, label, block, offer, copy, notice);

CL_ENUM(ProgramSelectorViewKind, shape, activation, hitRule, mode);

struct ProgramSelectorView {
  std::string rowKey;
  std::string selectorKey;
  ProgramSelectorViewKind kind;
  std::string label;
  std::string current;
  base::Json currentBlock;
  bool open;
  base::Array<base::Ref<SelectorOptionView>> options;
  base::Ref<CopyInfo> copy;
};
CL_FIELDS(ProgramSelectorView, rowKey, selectorKey, kind, label, current, currentBlock, open, options, copy);

struct RechargeSourceItemView {
  std::string rowKey;
  std::string block;
  std::string path;
  std::string label;
  base::Null<base::Ref<StepPair>> step;
  base::Null<base::Ref<PricedSpellOffer>> remove;
  base::Ref<CopyInfo> copy;
  base::Ref<RowNotice> notice;
};
CL_FIELDS(RechargeSourceItemView, rowKey, block, path, label, step, remove, copy, notice);

struct RechargeAddChoiceView {
  std::string rowKey;
  std::string block;
  std::string label;
  std::string value;
  base::Ref<PricedSpellOffer> offer;
  base::Ref<CopyInfo> copy;
  base::Ref<RowNotice> notice;
};
CL_FIELDS(RechargeAddChoiceView, rowKey, block, label, value, offer, copy, notice);

CL_ENUM(ProgramSlotViewTag, equipped, empty);

CL_ENUM(EquippedProgramViewActiveAdditionFamily, damage, control, protection, mobility, vision, summons, signature, conditions, other, all);

struct EquippedProgramView {
  ProgramSlotViewTag kind = ProgramSlotViewTag::equipped;
  std::string rowKey;
  std::string programId;
  base::Null<double> slotIndex;
  base::Null<std::string> keyLabel;
  std::string name;
  base::Ref<sim::ProgramDef> spell;
  base::Null<std::string> mainBlock;
  std::string summary;
  std::string counterplay;
  double programPrice;
  double investedLevel;
  base::Ref<PipsView> pips;
  std::string summaryText;
  bool expanded;
  base::Null<base::Ref<PricedSpellOffer>> headerUp;
  base::Null<base::Ref<PricedSpellOffer>> headerDown;
  bool headerDownSells;
  base::Null<base::Ref<PricedSpellOffer>> removeOffer;
  base::Array<base::Ref<ProgramSelectorView>> selectors;
  base::Array<base::Ref<RechargeSourceItemView>> rechargeSources;
  base::Array<base::Ref<RechargeAddChoiceView>> rechargeChoices;
  bool rechargeAddOpen;
  std::string rechargeAddRowKey;
  base::Array<base::Ref<ProgramStepRowView>> activeRows;
  base::Array<base::Ref<EffectRowView>> effects;
  base::Array<base::Ref<ProgramStepRowView>> uninvestedScalingRows;
  bool scalingOpen;
  std::string scalingRowKey;
  base::Array<base::Ref<BlockRemoveRowView>> removalRows;
  base::Array<base::Ref<BlockAddRowView>> additionRows;
  base::Array<base::Ref<FamilyGroupView<base::Ref<BlockAddRowView>>>> additionGroups;
  base::Array<base::Ref<FamilyMeta>> additionFamilies;
  EquippedProgramViewActiveAdditionFamily activeAdditionFamily;
  bool addEffectsOpen;
  std::string addEffectsRowKey;
  base::Ref<RowNotice> notice;
};
CL_FIELDS(EquippedProgramView, kind, rowKey, programId, slotIndex, keyLabel, name, spell, mainBlock, summary, counterplay, programPrice,
          investedLevel, pips, summaryText, expanded, headerUp, headerDown, headerDownSells, removeOffer, selectors, rechargeSources, rechargeChoices,
          rechargeAddOpen, rechargeAddRowKey, activeRows, effects, uninvestedScalingRows, scalingOpen, scalingRowKey, removalRows, additionRows,
          additionGroups, additionFamilies, activeAdditionFamily, addEffectsOpen, addEffectsRowKey, notice);
CL_TAG(EquippedProgramView, kind);

CL_ENUM(EmptySlotViewActiveFamily, damage, control, protection, mobility, vision, summons, signature, conditions, other, all);

struct EmptySlotView {
  ProgramSlotViewTag kind = ProgramSlotViewTag::empty;
  std::string rowKey;
  double slotIndex;
  std::string keyLabel;
  bool open;
  bool canOpen;
  base::Null<double> minPrice;
  double minMissing;
  base::Null<std::string> lock;
  base::Array<base::Ref<StarterChoiceView>> choices;
  base::Array<base::Ref<FamilyGroupView<base::Ref<StarterChoiceView>>>> choiceGroups;
  base::Array<base::Ref<FamilyMeta>> choiceFamilies;
  EmptySlotViewActiveFamily activeFamily;
};
CL_FIELDS(EmptySlotView, kind, rowKey, slotIndex, keyLabel, open, canOpen, minPrice, minMissing, lock, choices, choiceGroups, choiceFamilies,
          activeFamily);
CL_TAG(EmptySlotView, kind);

using ProgramSlotView = base::Union<EquippedProgramView, EmptySlotView>;

struct SheetViewModelInnate {
  std::string key;
  std::string name;
  base::Ref<sim::ProgramDef> spell;
};
CL_FIELDS(SheetViewModelInnate, key, name, spell);

CL_ENUM(SheetViewModelActivePassiveFamily, damage, control, protection, mobility, vision, summons, signature, conditions, other, all);

struct SheetViewModel {
  double credits;
  bool canShop;
  bool pending;
  std::string query;
  bool searching;
  double chassisLevel;
  double chassisRadius;
  double chassisBonusHp;
  base::Array<base::Ref<BodyGroupView>> bodyGroups;
  base::Array<ProgramSlotView> programSlots;
  base::Null<base::Ref<SheetViewModelInnate>> innate;
  base::Array<base::Ref<EquippedProgramView>> passives;
  bool addPassiveOpen;
  std::string addPassiveRowKey;
  base::Array<base::Ref<StarterChoiceView>> passiveChoices;
  base::Array<base::Ref<FamilyGroupView<base::Ref<StarterChoiceView>>>> passiveGroups;
  base::Array<base::Ref<FamilyMeta>> passiveFamilies;
  SheetViewModelActivePassiveFamily activePassiveFamily;
  double totalPassiveOffers;
  base::Array<std::string> navRows;
  double affordableAt;
};
CL_FIELDS(SheetViewModel, credits, canShop, pending, query, searching, chassisLevel, chassisRadius, chassisBonusHp, bodyGroups, programSlots, innate,
          passives, addPassiveOpen, addPassiveRowKey, passiveChoices, passiveGroups, passiveFamilies, activePassiveFamily, totalPassiveOffers,
          navRows, affordableAt);

}  // namespace cl::client
