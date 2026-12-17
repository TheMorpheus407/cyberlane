// Shared view-model and UI-state types for the character-sheet shop (pure, no DOM).
import type { ProgramDef } from "@cyberlane/protocol";
import type { PricedOffer, PricedSpellOffer, PricedStarterOffer } from "./characterModel.ts";
import type { CopyInfo, FamilyMeta, ShopFamily } from "./sheetCopy.ts";
import type { StepPair } from "./sheetPairs.ts";

export interface SheetUiState {
  query: string;
  collapsedGroups: Set<string>;
  expandedPrograms: Set<string>;
  expandedEffects: Set<string>;
  openParamScaling: Set<string>;
  scalingQueries: Map<string, string>;
  openStarterSlot: number | null;
  openAddEffects: Set<string>;
  openAddScaling: Set<string>;
  openSelectors: Set<string>;
  openRechargeAdd: Set<string>;
  addPassiveOpen: boolean;
  familyFilter: Map<string, ShopFamily | "all">;
}

export function createSheetUiState(): SheetUiState {
  return {
    query: "",
    collapsedGroups: new Set(),
    expandedPrograms: new Set(),
    expandedEffects: new Set(),
    openParamScaling: new Set(),
    scalingQueries: new Map(),
    openStarterSlot: null,
    openAddEffects: new Set(),
    openAddScaling: new Set(),
    openSelectors: new Set(),
    openRechargeAdd: new Set(),
    addPassiveOpen: false,
    familyFilter: new Map(),
  };
}

export interface PipsView {
  total: number;
  filled: number;
  tier: number;
}

export interface RowNotice {
  feedback: { kind: "buy" | "sell"; text: string } | null;
  error: string | null;
}

export interface InspectorData {
  title: string;
  badge: string;
  summary: string;
  counterplay: string;
  side: "body" | "right";
}

export interface StatRowView {
  rowKey: string;
  id: string;
  label: string;
  unit: string;
  group: string;
  level: number;
  maxLevel: number;
  pips: PipsView;
  currentText: string;
  nextText: string | null;
  detail: string;
  summary: string;
  counterplay: string;
  rowHint: string | null;
  up: PricedOffer | null;
  down: PricedOffer | null;
  notice: RowNotice;
}

export interface BodyGroupView {
  id: string;
  rowKey: string;
  label: string;
  collapsed: boolean;
  rows: StatRowView[];
}

export interface FamilyGroupView<T> {
  id: ShopFamily;
  label: string;
  shortLabel: string;
  items: T[];
}

export interface StarterChoiceView {
  rowKey: string;
  offer: PricedStarterOffer;
  family: ShopFamily;
  summary: string;
  counterplay: string;
  mainBlock: string | null;
  slotIndex?: number;
  notice: RowNotice;
}

export interface ProgramStepRowView {
  rowKey: string;
  pair: StepPair;
  copy: CopyInfo;
  notice: RowNotice;
  activeScaling: ProgramStepRowView[];
  availableScaling: ProgramStepRowView[];
  scalingGroups: { label: string; items: ProgramStepRowView[] }[];
  scalingQuery: string;
  scalingOpen: boolean;
  scalingRowKey: string;
}

export interface EffectRowView {
  rowKey: string;
  effectKey: string;
  path: string;
  block: string;
  label: string;
  summaryText: string;
  expanded: boolean;
  headerUp: PricedSpellOffer | null;
  headerDown: PricedSpellOffer | null;
  headerDownRemoves: boolean;
  remove: PricedSpellOffer | null;
  selectors: ProgramSelectorView[];
  params: ProgramStepRowView[];
  orphanScaling: ProgramStepRowView[];
  orphanOpen: boolean;
  orphanRowKey: string;
  copy: CopyInfo;
  notice: RowNotice;
}

export interface BlockRemoveRowView {
  rowKey: string;
  offer: PricedSpellOffer;
  copy: CopyInfo;
  notice: RowNotice;
}

export interface BlockAddRowView {
  rowKey: string;
  offer: PricedSpellOffer;
  family: ShopFamily;
  copy: CopyInfo;
  notice: RowNotice;
}

export interface SelectorOptionView {
  rowKey: string;
  label: string;
  block: string;
  offer: PricedSpellOffer;
  copy: CopyInfo;
  notice: RowNotice;
}

export interface ProgramSelectorView {
  rowKey: string;
  selectorKey: string;
  kind: "shape" | "activation" | "hitRule" | "mode";
  label: string;
  current: string;
  currentBlock: string;
  open: boolean;
  options: SelectorOptionView[];
  copy: CopyInfo;
}

export interface RechargeSourceItemView {
  rowKey: string;
  block: string;
  path: string;
  label: string;
  step: StepPair | null;
  remove: PricedSpellOffer | null;
  copy: CopyInfo;
  notice: RowNotice;
}

export interface RechargeAddChoiceView {
  rowKey: string;
  block: string;
  label: string;
  value: string;
  offer: PricedSpellOffer;
  copy: CopyInfo;
  notice: RowNotice;
}

export interface EquippedProgramView {
  kind: "equipped";
  rowKey: string;
  programId: string;
  slotIndex: number | null;
  keyLabel: string | null;
  name: string;
  spell: ProgramDef;
  mainBlock: string | null;
  summary: string;
  counterplay: string;
  programPrice: number;
  investedLevel: number;
  pips: PipsView;
  summaryText: string;
  expanded: boolean;
  headerUp: PricedSpellOffer | null;
  headerDown: PricedSpellOffer | null;
  headerDownSells: boolean;
  removeOffer: PricedSpellOffer | null;
  selectors: ProgramSelectorView[];
  rechargeSources: RechargeSourceItemView[];
  rechargeChoices: RechargeAddChoiceView[];
  rechargeAddOpen: boolean;
  rechargeAddRowKey: string;
  activeRows: ProgramStepRowView[];
  effects: EffectRowView[];
  uninvestedScalingRows: ProgramStepRowView[];
  scalingOpen: boolean;
  scalingRowKey: string;
  removalRows: BlockRemoveRowView[];
  additionRows: BlockAddRowView[];
  additionGroups: FamilyGroupView<BlockAddRowView>[];
  additionFamilies: readonly FamilyMeta[];
  activeAdditionFamily: ShopFamily | "all";
  addEffectsOpen: boolean;
  addEffectsRowKey: string;
  notice: RowNotice;
}

export interface EmptySlotView {
  kind: "empty";
  rowKey: string;
  slotIndex: number;
  keyLabel: string;
  open: boolean;
  canOpen: boolean;
  minPrice: number | null;
  minMissing: number;
  lock: string | null;
  choices: StarterChoiceView[];
  choiceGroups: FamilyGroupView<StarterChoiceView>[];
  choiceFamilies: readonly FamilyMeta[];
  activeFamily: ShopFamily | "all";
}

export type ProgramSlotView = EquippedProgramView | EmptySlotView;

export interface SheetViewModel {
  credits: number;
  canShop: boolean;
  pending: boolean;
  query: string;
  searching: boolean;
  chassisLevel: number;
  chassisRadius: number;
  chassisBonusHp: number;
  bodyGroups: BodyGroupView[];
  programSlots: ProgramSlotView[];
  innate: { key: string; name: string; spell: ProgramDef } | null;
  passives: EquippedProgramView[];
  addPassiveOpen: boolean;
  addPassiveRowKey: string;
  passiveChoices: StarterChoiceView[];
  passiveGroups: FamilyGroupView<StarterChoiceView>[];
  passiveFamilies: readonly FamilyMeta[];
  activePassiveFamily: ShopFamily | "all";
  totalPassiveOffers: number;
  navRows: string[];
  affordableAt: number;
}
