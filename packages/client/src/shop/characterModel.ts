import { DEFAULT_CATALOGUE, readStandingStat, type Standing } from "@cyberlane/sim";
import type { BalanceData, BuildRequest, CatalogueStep, Preview, ProgramValueView, ProgramDef, StepDirection, StepKind } from "@cyberlane/sim";
import type { PlayerView } from "@cyberlane/protocol";
import { innateUplinkDef } from "../programs/model.ts";
import { describeBlock, primaryProgramBlock, type ShopFamily } from "./sheetCopy.ts";
import { starterFacts } from "./starters.ts";

export interface Offer {
  id: string;
  name: string;
  before: string;
  after: string;
  resolvedBefore?: string;
  resolvedAfter?: string;
  price: number;
  refund: number;
  direction: StepDirection;
  kind: StepKind;
  sellRestricted?: boolean;
  build: BuildRequest;
}

export interface SpellOffer extends Offer {
  dormantScale?: boolean;
  scaleStat?: CatalogueStep["scaleStat"];
  scalesParam?: string;
  block: string;
  path: string;
  field: string;
}

export interface StarterOffer extends Offer {
  spell: ProgramDef;
  entryKind: "active" | "passive";
  family: ShopFamily;
  summary: string;
  counterplay: string;
  mainBlock: string | null;
  facts: ReturnType<typeof starterFacts>;
}

export interface StatPlan {
  id: string;
  label: string;
  unit: string;
  group: string;
  level: number;
  maxLevel: number;
  value: number;
  perLevel: number;
  next: Offer | null;
  prev: Offer | null;
  detail: string;
  summary: string;
  counterplay: string;
  rowHint: string | null;
}

export interface SlotPlan {
  id: string | null;
  spell: ProgramDef | null;
  mainBlock: string | null;
  summary: string;
  counterplay: string;
  readonly programPrice: number;
  readonly values: ProgramValueView[];
  readonly offers: SpellOffer[];
  readonly remove: SpellOffer | null;
}

export interface CharacterPlan {
  stats: StatPlan[];
  slots: SlotPlan[];
  passives: SlotPlan[];
  starters: StarterOffer[];
  passiveOffers: StarterOffer[];
  innate: ProgramDef | null;
  chassisBonusHp: number;
}

function stepOrder(s: CatalogueStep): number {
  if (s.kind === "programRemove") return 7;
  if (s.kind === "blockRemove") return 6;
  if (s.kind === "conditionWrap") return 5;
  if (s.kind === "sourceAdd") return 4;
  if (s.kind === "shape" || s.kind === "activation" || s.kind === "hitRule") return 4;
  if (s.direction === "down") return 3;
  if (s.kind === "blockAdd") return 2;
  if (s.kind === "scaling") return 1;
  return 0;
}

function toOffer(step: CatalogueStep): Offer {
  return {
    id: step.id,
    name: step.label,
    before: step.before,
    after: step.after,
    resolvedBefore: step.resolvedBefore,
    resolvedAfter: step.resolvedAfter,
    price: step.cost,
    refund: step.refund,
    direction: step.direction,
    kind: step.kind,
    sellRestricted: !!step.lockedSeconds,
    build: step.build,
  };
}

function toSpellOffer(step: CatalogueStep, standing: Standing): SpellOffer {
  return {
    ...toOffer(step),
    dormantScale: !!step.scaleStat && step.scaleStat !== "perStack" && step.scaleStat !== "perMetre"
      && readStandingStat(standing, step.scaleStat) === 0,
    scaleStat: step.scaleStat, scalesParam: step.scalesParam,
    block: step.block,
    path: step.path,
    field: step.field,
  };
}

function buildSlot(draft: BuildRequest, preview: Preview, standing: Standing, id: string | null, spell: ProgramDef | null): SlotPlan {
  if (!spell) {
    return {
      id: null, spell: null, mainBlock: null, summary: "", counterplay: "",
      programPrice: 0, values: [], offers: [], remove: null,
    };
  }
  const compiled = preview.validate(spell).program ?? null;
  const entry = DEFAULT_CATALOGUE.programs.find(p => p.id === spell.id.replace(/-\d+$/, ""));
  const mainBlock = primaryProgramBlock(compiled);
  const copy = entry ? { summary: entry.description ?? "", counterplay: entry.counterplay ?? "" } : describeBlock(mainBlock ?? "");
  // Ask the catalogue which steps it locks once per revision. The view supplies the live duration.
  const lockProbe = { sellLockSeconds: { [spell.id]: 1 } };
  let offers: SpellOffer[] | undefined;
  let cached: ReturnType<Preview["programCatalogue"]> | undefined;
  const load = () => {
    if (cached === undefined) cached = preview.programCatalogue(draft, spell.id, undefined, lockProbe);
    return cached;
  };
  return {
    id,
    spell,
    mainBlock,
    summary: copy.summary,
    counterplay: copy.counterplay,
    get programPrice() {
      return load()?.price ?? 0;
    },
    get values() {
      return load()?.values ?? [];
    },
    get offers() {
      return offers ??= (load()?.steps ?? []).slice().sort((a, b) => stepOrder(a) - stepOrder(b)).map(step => toSpellOffer(step, standing));
    },
    get remove() {
      const rem = load()?.remove ?? null;
      return rem ? toSpellOffer(rem, standing) : null;
    },
  };
}

/** Price the whole build once per revision. Income ticks only change which offers can be used. */
export function characterPlan(balance: BalanceData, draft: BuildRequest, preview: Preview, ids: readonly (string | null)[]): CharacterPlan {
  const programs = draft.programs ?? [];
  const standing = preview.standing(draft.augments);
  const innate = innateUplinkDef(balance);
  const stats = preview.statEntries(draft).map((s): StatPlan => {
    const unitSuffix = s.unit ? ` ${s.unit}` : "";
    return {
      id: s.id,
      label: s.label,
      unit: s.unit,
      group: s.group,
      level: s.level,
      maxLevel: s.maxLevel,
      value: s.value,
      perLevel: s.perLevel,
      next: s.up ? toOffer(s.up) : null,
      prev: s.down ? toOffer(s.down) : null,
      detail: `${s.label} (+${s.perLevel}${unitSuffix}/lv · no level cap)`,
      summary: s.description ?? "",
      counterplay: s.counterplay ?? "",
      rowHint: s.tradeOff ?? null,
    };
  });

  const chassisAug = (balance.augments as Record<string, { integrityPerLevel?: number } | undefined>).chassis;
  const chassisLevel = stats.find(s => s.id === "chassis")?.level ?? 0;
  const chassisBonusHp = chassisLevel * (chassisAug?.integrityPerLevel ?? 40);

  // A starter the build holds already buys a further copy: its offer says so, so that it is never taken for an upgrade.
  const held = new Set((draft.programs ?? []).map(p => p.id.replace(/-\d+$/, "")));
  const allAdditions = preview.additionSteps(draft).flatMap((step): StarterOffer[] => {
    if (!step.program) return [];
    const compiled = preview.validate(step.program).program ?? null;
    return [{
      ...toOffer(step),
      ...(held.has(step.targetId) ? { name: `${step.label} (a second copy)` } : {}),
      id: step.targetId,
      before: "",
      after: step.entrySummary ?? step.after,
      spell: step.program,
      entryKind: step.entryKind ?? "active",
      family: step.entryFamily ?? "other",
      summary: step.entryDescription ?? "",
      counterplay: step.entryCounterplay ?? "",
      mainBlock: primaryProgramBlock(compiled),
      facts: compiled ? starterFacts(compiled, standing) : [],
    }];
  });
  const starters = allAdditions.filter(o => o.entryKind === "active").sort((a, b) => a.price - b.price);
  const passiveOffers = allAdditions.filter(o => o.entryKind === "passive").sort((a, b) => a.price - b.price);

  const slotted = new Set(ids.filter((id): id is string => id !== null));
  const slots = ids.map((id): SlotPlan => buildSlot(draft, preview, standing, id, programs.find(p => p.id === id) ?? null));
  const passives = programs.filter(p => !slotted.has(p.id)).map((p): SlotPlan => buildSlot(draft, preview, standing, p.id, p));
  return { stats, slots, passives, starters, passiveOffers, innate, chassisBonusHp };
}

type Wallet = Pick<PlayerView["self"], "canShop" | "credits"> & {
  /** Remaining post-use sell lock seconds (> 0) per equipped Program id. */
  sellLocks?: Record<string, number>;
};

export function missingCredits(wallet: Wallet, price: number): number {
  return Math.max(0, price - wallet.credits);
}

export function purchaseLock(wallet: Wallet, price: number, pending: boolean): string | null {
  if (!wallet.canShop) return "Return to base";
  if (pending) return "Pending";
  return wallet.credits < price ? `Need ${price - wallet.credits} CR` : null;
}

export function canAffordPurchase(plan: CharacterPlan, wallet: Wallet, pending: boolean, quoted: (build: BuildRequest, estimate: number) => number): boolean {
  if (!wallet.canShop || pending) return false;
  const affordable = (offer: Offer) => offer.direction === "up" && purchaseLock(wallet, quoted(offer.build, offer.price), pending) === null;
  return plan.stats.some(stat => stat.next && affordable(stat.next))
    || (plan.slots.some(slot => !slot.spell) && plan.starters.some(affordable))
    || plan.passiveOffers.some(affordable)
    || plan.slots.some(slot => slot.offers.some(affordable))
    || plan.passives.some(slot => slot.offers.some(affordable));
}

export function characterModel(plan: CharacterPlan, wallet: Wallet, pending: boolean, quoted = (_build: BuildRequest, estimate: number, _field?: "price" | "refund") => estimate) {
  const offer = <T extends Offer>(o: T, lockSecs = 0) => {
    const price = quoted(o.build, o.price);
    const missing = missingCredits(wallet, price);
    const lockedSeconds = o.sellRestricted ? lockSecs : 0;
    return { ...o, price, refund: o.refund ? quoted(o.build, o.refund, "refund") : 0, missing, lockedSeconds, lock: lockedSeconds ? `Locked for ${lockedSeconds}s after use` : purchaseLock(wallet, price, pending) };
  };
  const starters = plan.starters.map(o => offer(o)).sort((a, b) => a.price - b.price);
  const passiveOffers = plan.passiveOffers.map(o => offer(o)).sort((a, b) => a.price - b.price);
  const wrapSlot = (s: SlotPlan) => {
    const lockSecs = s.spell && wallet.sellLocks ? (wallet.sellLocks[s.spell.id] ?? 0) : 0;
    return {
      id: s.id,
      spell: s.spell,
      mainBlock: s.mainBlock,
      summary: s.summary,
      counterplay: s.counterplay,
      sellLockSeconds: lockSecs,
      get programPrice() { return s.programPrice; },
      get values() { return s.values; },
      get upgrades() { return s.offers.map(o => offer(o, lockSecs)); },
      get remove() { return s.remove ? offer(s.remove, lockSecs) : null; },
    };
  };
  return {
    credits: wallet.credits,
    canShop: wallet.canShop,
    pending,
    innate: plan.innate,
    chassisBonusHp: plan.chassisBonusHp,
    starters,
    passiveOffers,
    quickStarter: starters.find(starter => starter.id === "needle") ?? null,
    stats: plan.stats.map(s => ({ ...s, next: s.next && offer(s.next), prev: s.prev && offer(s.prev) })),
    slots: plan.slots.map(wrapSlot),
    passives: plan.passives.map(wrapSlot),
  };
}

export type CharacterModel = ReturnType<typeof characterModel>;
export type PricedOffer = ReturnType<typeof characterModel>["stats"][number]["next"] & {};
export type PricedSpellOffer = CharacterModel["slots"][number]["upgrades"][number];
export type PricedStarterOffer = CharacterModel["starters"][number];
export type Purchase =
  | PricedStarterOffer
  | CharacterModel["passiveOffers"][number]
  | NonNullable<CharacterModel["stats"][number]["next"]>
  | PricedSpellOffer;
