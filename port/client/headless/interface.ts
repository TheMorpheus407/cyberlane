// The interface's half of the frame, without a page: the reference of native/client/frame/hud and frame/shop.
// What packages/client/src/game/hud.ts, recap.ts, minimap.ts and shop/shop.ts with sheetView.ts do between the
// match and the screen, with the drawing taken out: which model is asked with which arguments, in which order per
// frame, and what lasts between frames (the banner queue, the toast, the kill feed, the recap's hits, the checkout
// of a purchase, the open rows of the sheet). Every text and number comes out of the translated models; nothing is
// worded here.
//
// A part of the frame is what its models returned, as plain data (`plain` below): a Program's visual is its id, name
// and icon tile, a build inside an offer is left out, sets and maps are lists. native/client/frame/hud.cpp and
// shop.cpp call the same models with the same arguments, write the same data for the tape, and lay it into the
// seam's structs (view/hud.h, view/shop.h).
import type { BuildRequest, Command, MatchStart, PlayerView, ProgramDef, TeamName, ViewEvent } from "@cyberlane/protocol";
import type { Preview, PriceBreakdown } from "@cyberlane/sim";
import { compileRules, createPreview, respawnDelay } from "@cyberlane/sim";
import { CombatNumbers, numberText } from "../../../packages/client/src/game/combatNumbersModel.ts";
import { chargeWaitModel } from "../../../packages/client/src/game/guide/chargeWaitModel.ts";
import { healAttribution, hitPriority, hitScale } from "../../../packages/client/src/game/hitFeedbackModel.ts";
import { actionBarModel, type SlotLock, type SlotStatus } from "../../../packages/client/src/game/hud/actionBarModel.ts";
import { advanceAnnouncements, emptyAnnouncements, objectiveBanners, type Banner, type ObjectiveBannerState } from "../../../packages/client/src/game/hud/announcementsModel.ts";
import { controlsModel } from "../../../packages/client/src/game/hud/controlsModel.ts";
import { formatClock } from "../../../packages/client/src/game/hud/formatModel.ts";
import { killFeedModel } from "../../../packages/client/src/game/hud/killFeedModel.ts";
import { showMessage, visibleMessage, type HudMessage } from "../../../packages/client/src/game/hud/messageModel.ts";
import { minimapModel, type MapPing } from "../../../packages/client/src/game/hud/minimapModel.ts";
import { buffModels, operativeModel, relayModel } from "../../../packages/client/src/game/hud/operativeModel.ts";
import { recapModel, recentHits, type Hit } from "../../../packages/client/src/game/hud/recapModel.ts";
import { resultModel, scoreboardModel } from "../../../packages/client/src/game/hud/scoreboardModel.ts";
import { teamStripModel } from "../../../packages/client/src/game/hud/teamsModel.ts";
import type { ObjectiveRules, WorldState } from "../../../packages/client/src/game/objectives.ts";
import { announcementsOf, CampMemory, minimapMarks, objectiveRules, worldStateFromView } from "../../../packages/client/src/game/objectives.ts";
import { describeProgram } from "../../../packages/client/src/programs/describe.ts";
import { programIcon } from "../../../packages/client/src/programs/focus.ts";
import type { ProgramBook, ProgramInfo } from "../../../packages/client/src/programs/model.ts";
import { innateUplinkDef } from "../../../packages/client/src/programs/model.ts";
import type { ProgramVisual } from "../../../packages/client/src/programs/visual.ts";
import { canAffordPurchase, characterModel, characterPlan, type CharacterPlan, type PricedOffer } from "../../../packages/client/src/shop/characterModel.ts";
import { Checkout, matchesPurchase, type Placement } from "../../../packages/client/src/shop/purchase.ts";
import { remainingSellLocks } from "../../../packages/client/src/shop/sellLock.ts";
import type { FamilyMeta, ShopFamily } from "../../../packages/client/src/shop/sheetCopy.ts";
import { buildSheetViewModel, type SheetViewModel } from "../../../packages/client/src/shop/sheetModel.ts";
import { findSheetStep, toggleSheetRow } from "../../../packages/client/src/shop/sheetNav.ts";
import { createSheetUiState, type EquippedProgramView, type ProgramStepRowView, type SheetUiState } from "../../../packages/client/src/shop/sheetTypes.ts";
import { DEFAULT_AUDIO_SETTINGS, type AudioSettings } from "../../../packages/client/src/audio/settingsModel.ts";
import type { AutoBuy } from "../../../packages/client/src/presets/autoBuy.ts";
import { reservedIds } from "../../../packages/client/src/shop/programIds.ts";
import { AudioDirector } from "./audio.ts";
import { ProgramEditor } from "./editor.ts";
import type { DrawnBody, Match, MatchFrame } from "./match.ts";
import type { BuildOrders } from "./orders.ts";
import { UPLINK_SLOT } from "./match.ts";
import type { PlayerIntent } from "./session.ts";
import { intentType } from "./session.ts";

type Json = Record<string, unknown>;

/** How long a line of the kill feed stays (hud/feedback.ts). */
const KILL_FEED_MS = 6000;
const KILL_FEED_LINES = 4;
/** The minimap's model is asked again at most this often (game.ts frame). */
const MINIMAP_MS = 100;
/** The pill of a confirmed purchase (shop.ts FEEDBACK_MS). */
const FEEDBACK_MS = 1800;

/** The bar flashes this long after a cast went out (actionbar.ts flash). */
const FLASH_MS = 260;

/** The banner of an own ultimate lasts this long, its badge form this long (sudoFx/cutIn.ts CUT_IN_MS, sudoCutInBadge). */
const CUT_IN_MS = 1150;
const CUT_IN_BADGE_MS = 900;

/** The announcements of the figures: the tag above the Program's name, and the title of a Program without a name (the `cutIn` of each game/*Fx kit). */
const CUT_IN_LOOKS: Record<string, { tag: string; fallbackTitle?: string }> = {
  sudo: { tag: "SUDO // OVERRIDE" },
  halo: { tag: "HALO // ENCORE" },
  magpie: { tag: "MAGPIE // SAY HELLO, DOLORES" },
  mvp: { tag: "MVP // LIVE DEMO" },
  afk: { tag: "AFK // AUTORUN" },
  oma: { tag: "OMA // FINAL INSPECTION" },
  hush: { tag: "HUSH // EVERREST MUTUAL" },
  lux: { tag: "LUX // LIVE", fallbackTitle: "CLIP THAT" },
  opal: { tag: "OPAL // PERFECTION DOESN'T AGE" },
  volty: { tag: "VOLTY // RENDERED BY HIGGSFIELD", fallbackTitle: "GENERATE" },
};

/** Where a number starts above its unit (combatFeedback.ts heightOf). */
function heightOf(p: DrawnBody): number {
  return p.kind === "structure" ? 2.8 : p.subtype === "wrecker" ? 2.05 : p.kind === "operative" ? 1.16 : Math.max(0.5, p.radius * 0.95);
}

/** Where the key labels come from: the player's bindings (session.ts hands in the desk's), else the table below. */
let labelSource: ((action: string) => string) | null = null;

/** The session's desk of settings names every action's key from now on. */
export function setKeyLabels(source: (action: string) => string): void {
  labelSource = source;
}

/** The label of an action's key (keybindings.ts keyLabel). */
export function keyLabel(action: string): string {
  return labelSource ? labelSource(action) : defaultKeyLabel(action);
}

/** Key labels as keybindings.ts words them (codeLabel) for a few default bindings, before a session exists. */
function defaultKeyLabel(action: string): string {
  const row1 = ["Q", "W", "E", "R", "D", "F"];
  const row2 = ["1", "2", "3", "4", "5", "6"];
  if (action.startsWith("program")) {
    const n = Number(action.slice(7)) - 1;
    const base = [...row1, ...row2][n % 12] ?? "";
    return n >= 12 ? `Shift+${base}` : base;
  }
  const named: Record<string, string> = { shop: "B", uplink: "T", scoreboard: "Tab", stop: "S", attackMove: "A", menu: "Esc", cameraLock: "Y", cameraCenter: "Space", pauseScripts: "X" };
  return named[action] ?? action;
}

/** programs/visuals.ts ProgramVisuals without the icon's file and CSS filter (those are the interface's). */
export class Visuals {
  private readonly book: ProgramBook;
  private readonly preview: Preview;
  private readonly cache = new Map<string, ProgramVisual | null>();

  constructor(book: ProgramBook, preview: Preview) {
    this.book = book;
    this.preview = preview;
  }

  of(def: ProgramDef): ProgramVisual | null {
    const key = JSON.stringify(def);
    const hit = this.cache.get(key);
    if (hit !== undefined) return hit;
    const info = this.book.info(def);
    let out: ProgramVisual | null = null;
    if (info) {
      const r = this.preview.explain({ augments: {}, programs: [def] });
      const alone = "programs" in r ? ((r as PriceBreakdown).programs[0] ?? null) : null;
      const icon = programIcon(info.prog, alone ?? undefined);
      out = { info, desc: describeProgram(info.prog, alone ?? undefined), icon: { set: icon.set, tile: icon.tile, url: "", filter: icon.damageType ?? "" }, alone };
    }
    if (this.cache.size > 300) this.cache.clear();
    this.cache.set(key, out);
    return out;
  }
}

/** A model's output as plain data for the frame (see the head of this file). */
export function plain(value: unknown): unknown {
  if (value === null || value === undefined) return null;
  if (typeof value === "function") return null;
  if (typeof value !== "object") return value;
  if (value instanceof Set) return [...value].map(plain);
  if (value instanceof Map) return [...value].map(([k, v]) => [plain(k), plain(v)]);
  if (Array.isArray(value)) return value.map(plain);
  const o = value as Record<string, unknown>;
  if (o.info && o.icon && typeof o.info === "object") {
    const info = o.info as { id: string; name: string; kind: string };
    const icon = o.icon as { set: string; tile: number; filter: string };
    return { id: info.id, name: info.name, kind: info.kind, set: icon.set, tile: icon.tile, tint: icon.filter };
  }
  const out: Json = {};
  for (const [k, v] of Object.entries(o)) {
    if (k === "build" || k === "prog" || k === "def") continue;
    if (k === "spell" && v && typeof v === "object") {
      out[k] = (v as { id: string }).id;
      continue;
    }
    if (typeof v === "function" || v === undefined) continue;
    out[k] = plain(v);
  }
  return out;
}

/**
 * The image for each Program row the sheet draws (sheetControls.ts programArt, sheetRows.ts for the Uplink), by the
 * row's key: the Program's visual as plain data. The sheet itself names a Program by its id only; the seam decides
 * between this tile and a dedicated shop tile as programArt does.
 */
export function sheetArt(vm: SheetViewModel, visuals: Visuals): Json {
  const art: Json = {};
  const put = (rowKey: string, def: ProgramDef): void => {
    const visual = visuals.of(def);
    if (visual) art[rowKey] = plain(visual);
  };
  for (const slot of vm.programSlots) {
    if (slot.kind === "equipped") put(slot.rowKey, slot.spell);
    else for (const group of slot.choiceGroups) for (const c of group.items) put(c.rowKey, c.offer.spell);
  }
  for (const p of vm.passives) put(p.rowKey, p.spell);
  for (const group of vm.passiveGroups) for (const c of group.items) put(c.rowKey, c.offer.spell);
  if (vm.innate) put("innate", vm.innate.spell);
  return art;
}

/**
 * What a button or chip inside a row does (view/intents.h ShopRowChoice): the callback of sheetView.ts behind it
 * (RowCallbacks, wired in sheetRows.ts, sheetDrawers.ts and sheetEffectRows.ts). The first four and `family` change
 * only the sheet's own state (applySheetChoice); `editor` and `buy` are the host's (the match shop, the build-order
 * editor).
 */
export type SheetChoice =
  | { kind: "addPassive" }
  | { kind: "paramScaling"; key: string }
  | { kind: "addEffects"; programId: string }
  | { kind: "addScaling"; programId: string }
  | { kind: "family"; filterKey: string; family: ShopFamily | "all" }
  | { kind: "editor"; spell: ProgramDef }
  | { kind: "buy"; offer: PricedOffer; rowKey: string };

/** The step rows as the sheet draws them, each with its `+ scaling` link (sheetEffectRows.ts drawStepPairRow). */
function drawnStepRows(rows: readonly ProgramStepRowView[], out: ProgramStepRowView[]): void {
  for (const r of rows) {
    out.push(r);
    drawnStepRows(r.activeScaling, out);
    if (r.scalingOpen) for (const group of r.scalingGroups) drawnStepRows(group.items, out);
  }
}

/** A button inside an open Program or passive (sheetRows.ts drawEquippedDrawer, sheetDrawers.ts, sheetEffectRows.ts). */
function choiceInEquipped(eq: EquippedProgramView, row: string, id: string): SheetChoice | null {
  if (!eq.expanded) return null;
  if (row === `actions:${eq.rowKey}`) {
    // The action line: `+ add effect`, `+ tuning`, `Editor ›`, and `Sell +N` unless the row's minus already sells.
    if (id === eq.addEffectsRowKey && eq.additionRows.length > 0) return { kind: "addEffects", programId: eq.programId };
    if (id === eq.scalingRowKey && eq.uninvestedScalingRows.length > 0) return { kind: "addScaling", programId: eq.programId };
    if (id === "editor") return { kind: "editor", spell: eq.spell };
    const sale = eq.removeOffer;
    if (sale && !eq.headerDownSells && id === sale.id) return { kind: "buy", offer: sale, rowKey: eq.rowKey };
    return null;
  }
  // A recharge source's ×.
  for (const r of eq.rechargeSources) if (row === r.rowKey && r.remove && id === r.remove.id) return { kind: "buy", offer: r.remove, rowKey: r.rowKey };
  const steps: ProgramStepRowView[] = [];
  drawnStepRows(eq.activeRows, steps);
  for (const eff of eq.effects) {
    if (!eff.expanded) continue;
    // An open effect's `Remove +N` and its `+ scaling` of scalings that belong to no parameter.
    if (row === `foot:${eff.rowKey}` && eff.remove && id === eff.remove.id) return { kind: "buy", offer: eff.remove, rowKey: eff.rowKey };
    if (row === id && id === eff.orphanRowKey && eff.orphanScaling.length > 0) return { kind: "paramScaling", key: id };
    drawnStepRows(eff.params, steps);
    if (eff.orphanOpen) drawnStepRows(eff.orphanScaling, steps);
  }
  if (eq.scalingOpen) drawnStepRows(eq.uninvestedScalingRows, steps);
  // A parameter's `+ scaling`.
  if (row === id && steps.some((r) => r.scalingRowKey === id && r.availableScaling.length > 0)) return { kind: "paramScaling", key: id };
  return null;
}

/** A chip over a drawer's list (sheetDrawers.ts drawFamilyBar): `All`, or a family; the selected family again is `All`. */
function familyChoice(vm: SheetViewModel, equipped: readonly EquippedProgramView[], filterKey: string, id: string): SheetChoice | null {
  let families: readonly FamilyMeta[];
  let active: ShopFamily | "all";
  if (filterKey === "starters") {
    const slot = vm.programSlots.find((s) => s.kind === "empty" && s.open);
    if (!slot || slot.kind !== "empty") return null;
    families = slot.choiceFamilies;
    active = slot.activeFamily;
  } else if (filterKey === "passives") {
    if (!vm.addPassiveOpen) return null;
    families = vm.passiveFamilies;
    active = vm.activePassiveFamily;
  } else if (filterKey.startsWith("add:")) {
    const eq = equipped.find((e) => e.programId === filterKey.slice(4) && e.expanded && e.addEffectsOpen && e.additionRows.length > 0);
    if (!eq) return null;
    families = eq.additionFamilies;
    active = eq.activeAdditionFamily;
  } else {
    return null;
  }
  if (families.length < 2) return null;
  if (id === "all") return { kind: "family", filterKey, family: "all" };
  const family = families.find((f) => f.id === id);
  return family ? { kind: "family", filterKey, family: active === family.id ? "all" : family.id } : null;
}

/**
 * The button or chip a ShopRowChoice names, in the sheet as it was drawn; null when no such button is shown. The row
 * is the line the seam made for the buttons (native/client/seam/seamFrame.cpp): `actions:<Program row>` (the action
 * line of an open Program), `foot:<effect row>` (an open effect's remove), `family:<filter key>` (the chips), a
 * recharge source's own row (its ×), or a toggle's own key (`+ add passive`, a parameter's `+ scaling`).
 */
export function findSheetChoice(vm: SheetViewModel, row: string, id: string): SheetChoice | null {
  const equipped: EquippedProgramView[] = [];
  for (const slot of vm.programSlots) if (slot.kind === "equipped") equipped.push(slot);
  equipped.push(...vm.passives);
  if (row.startsWith("family:")) return familyChoice(vm, equipped, row.slice(7), id);
  if (row === id && id === vm.addPassiveRowKey && vm.totalPassiveOffers > 0) return { kind: "addPassive" };
  for (const eq of equipped) {
    const hit = choiceInEquipped(eq, row, id);
    if (hit) return hit;
  }
  return null;
}

/** sheetView.ts toggleSet. */
function toggleKey(set: Set<string>, id: string): void {
  if (set.has(id)) set.delete(id);
  else set.add(id);
}

/** The sheet's own callbacks of sheetView.ts draw (and toggleAddPassive): returns false for a choice that is the host's. */
export function applySheetChoice(ui: SheetUiState, choice: SheetChoice): boolean {
  switch (choice.kind) {
    case "addPassive":
      ui.addPassiveOpen = !ui.addPassiveOpen;
      return true;
    case "paramScaling":
      toggleKey(ui.openParamScaling, choice.key);
      return true;
    case "addEffects":
      toggleKey(ui.openAddEffects, choice.programId);
      return true;
    case "addScaling":
      toggleKey(ui.openAddScaling, choice.programId);
      return true;
    case "family":
      ui.familyFilter.set(choice.filterKey, choice.family);
      return true;
    default:
      return false;
  }
}

/** sheetView.ts filterScaling: the text of an open scaling list's search box (the seam names its row `search:<the list's key>`). */
export function querySheetRow(ui: SheetUiState, row: string, text: string): boolean {
  if (!row.startsWith("search:")) return false;
  ui.scalingQueries.set(row.slice(7), text);
  return true;
}

export class Interface {
  shopOpen = false;
  scoreboard = false;

  private readonly start: MatchStart;
  private readonly match: Match;
  private readonly preview: Preview;
  private readonly visuals: Visuals;
  private readonly rules: ReturnType<typeof compileRules>;
  private readonly objRules: ObjectiveRules;
  private readonly campMemory = new CampMemory();
  // ---- hud.ts
  private readonly observedRespawns = new Map<number, number>();
  private queue = emptyAnnouncements;
  private message: HudMessage | null = null;
  private objectiveState: ObjectiveBannerState = { openCores: null, firstNodeSeen: null };
  private readonly feed: { line: unknown; until: number }[] = [];
  private pings: MapPing[] = [];
  private minimap: unknown = null;
  private minimapAt = -Infinity;
  private worldState: WorldState | null = null;
  private readonly numbers = new CombatNumbers();
  /** Settings the interface reads (settings.ts): numbers on, motion reduced, the ultimate's banner in full. */
  damageNumbers = true;
  reducedMotion = false;
  ultimateCutIn = true;
  // ---- sudoFx/cutIn.ts
  private cutIn: { full: boolean; figure: string; tag: string; title: string; since: number } | null = null;
  private cutInAt = -Infinity;
  // ---- recap.ts
  private hits: Hit[] = [];
  private recapOffline = false;
  private recapWasAlive = true;
  private recap: { killer: string; rows: Hit[]; model: unknown } | null = null;
  private killer: string | null = null;
  // ---- shop.ts
  private readonly checkout: Checkout;
  private readonly ui: SheetUiState = createSheetUiState();
  private plan: CharacterPlan | null = null;
  private version = -1;
  private vm: SheetViewModel | null = null;
  /** sheetView.ts `vm`: the sheet as it was last drawn, kept while the shop is closed. */
  private drawn: SheetViewModel | null = null;
  /** sheetView.ts pendingExpandEffect: the next draw opens the effect a purchase added. */
  private pendingExpandEffect: { programId: string; known: Set<string> } | null = null;
  private lastView: PlayerView | null = null;
  // ---- sound, auto-buy, the advanced editor
  readonly audio: AudioDirector;
  private readonly autoBuy: AutoBuy | null;
  private readonly editor: ProgramEditor;
  private readonly notices: string[] = [];
  private clock = 0;

  /**
   * `sound`: the player's sound settings, which the session keeps current (the browser's engine read the player's, so a
   * match follows its volumes, mix and mute as the menu does).
   */
  constructor(start: MatchStart, match: Match, orders: BuildOrders, sound: AudioSettings = DEFAULT_AUDIO_SETTINGS) {
    this.start = start;
    this.match = match;
    this.preview = createPreview(start.balance, start.pricing, start.windowTicks, start.mode.teamSize);
    this.visuals = new Visuals(match.book, this.preview);
    this.rules = compileRules(start.balance);
    this.objRules = objectiveRules(start.balance);
    this.checkout = new Checkout((cmd: Command) => match.sendCommand(cmd));
    this.audio = new AudioDirector(start, sound, (seat, program) => match.infoOf(seat, program), (id) => match.seatOf(id), (id) => match.lastPos.get(id));
    // game.ts constructor: the build order in force buys by itself; what it says at the start is a toast of the first frame.
    this.autoBuy = orders.startAutoBuy(start, this.preview, (cmd: Command) => match.sendCommand(cmd), (text: string) => {
      this.notices.push(text);
    });
    this.editor = new ProgramEditor(this.preview, reservedIds(innateUplinkDef(start.balance)), (build, name, price, rowKey) => this.buy(build, name, price, undefined, 0, rowKey, this.clock));
  }

  // ---- What the session hands on (game.ts onMessage).

  onAck(n: number, seq: number): void {
    this.checkout.ack(n, seq);
    this.autoBuy?.onAck(n, seq);
  }

  onRefused(n: number, now: number): void {
    this.checkout.refused(n, now);
    this.autoBuy?.onRefused(n, now);
  }

  /** hud.ts toast. */
  private toast(text: string, now: number): void {
    this.message = showMessage(this.message, text, now);
  }

  private enqueue(banner: Banner, now: number): void {
    this.queue = advanceAnnouncements(this.queue, now, banner);
  }

  /** game.ts triggerSudoCast and sudoFx/cutIn.ts trigger: an own cast that is an ultimate is announced. */
  private announce(slot: number, info: ProgramInfo, stage: number, now: number): void {
    if (info.recall) return;
    const st = info.stages[stage] ?? info.stages[0];
    const isUltimate = slot === 3 || info.id === "pulse" || info.id === "timestop" || info.id === "refresh" || st.shape.kind === "nova";
    if (!isUltimate) return;
    const figure = this.start.roster[this.start.seat]?.figure ?? "";
    const look = CUT_IN_LOOKS[figure];
    if (!look || now - this.cutInAt < CUT_IN_MS * 0.6) return;
    this.cutInAt = now;
    this.cutIn = { full: this.ultimateCutIn && !this.reducedMotion, figure, tag: look.tag, title: info.name.trim().toUpperCase() || (look.fallbackTitle ?? "OVERRIDE"), since: now };
  }

  /** hud.ts observe: a view whose events have reached the picture. */
  private observe(view: PlayerView, now: number): void {
    const objectives = objectiveBanners(this.objectiveState, view);
    this.objectiveState = objectives.state;
    for (const banner of objectives.banners) this.enqueue(banner, now);
    for (const event of view.events) {
      if (event.type === "kill") this.observedRespawns.set(event.victimSeat, event.tick + respawnDelay(this.rules, event.tick));
    }
  }

  /** shop.ts onEvent. */
  private shopEvent(e: ViewEvent, view: PlayerView, now: number): void {
    const p = this.checkout.pending;
    if (e.type === "purchase" && p && !matchesPurchase(p.intent.build, view.self.build, this.preview)) return;
    this.checkout.event(e, now);
    const installed = this.checkout.installed;
    if (e.type === "purchase" && installed && e.revision === installed.revision + 1) this.plan = null;
  }

  private planFor(self: PlayerView["self"]): CharacterPlan {
    if (this.version !== self.revision || !this.plan) {
      this.plan = characterPlan(this.start.balance, self.build, this.preview, this.match.slots);
      this.version = self.revision;
    }
    return this.plan;
  }

  /** shop.ts buy. */
  private buy(build: BuildRequest, name: string, estimate: number, placement: Placement | undefined, refund: number, rowKey: string | undefined, now: number): void {
    const self = this.lastView?.self;
    if (!self || estimate < 0 || this.version !== self.revision) return;
    const price = this.checkout.price(build, self.revision, estimate);
    this.checkout.buy({ build, name, revision: self.revision, price, refund, placement, rowKey }, self, now);
  }

  /** shop.ts the sheet's `buy` action: nothing while a sell lock runs, away from the shop, a purchase on its way or Credits short. */
  private take(offer: PricedOffer, rowKey: string, slotIndex: number | undefined, spell: ProgramDef | undefined, now: number): void {
    const self = this.lastView?.self;
    if (offer.lockedSeconds || !self || !self.canShop || !!this.checkout.pending || self.credits < offer.price) return;
    const placement = slotIndex !== undefined && spell ? { index: slotIndex, id: spell.id, key: keyLabel(`program${slotIndex + 1}`) } : undefined;
    this.buy(offer.build, offer.name, offer.price, placement, offer.refund, rowKey, now);
  }

  /** shop.ts openInEditor: the advanced editor in place of the sheet, straight into the Program of the row. */
  private openInEditor(spell: ProgramDef, now: number): void {
    this.editor.intent({ type: "EditorOpen", open: true }, now);
    const view = this.lastView;
    if (view) {
      const revision = view.self.revision;
      this.editor.update(view, !!this.checkout.pending, (b, cost) => this.checkout.price(b, revision, cost), remainingSellLocks(view, this.start.tickRate), this.checkout.rowError);
    }
    this.editor.openProgram(spell);
  }

  /** sheetView.ts onProgramInstalled: the drawer the purchase came from closes. */
  private onProgramInstalled(slotIndex: number | undefined, isPassive: boolean): void {
    if (slotIndex !== undefined && this.ui.openStarterSlot === slotIndex) {
      this.ui.openStarterSlot = null;
      this.ui.familyFilter.delete("starters");
    }
    if (isPassive) {
      this.ui.addPassiveOpen = false;
      this.ui.familyFilter.delete("passives");
    }
  }

  /** sheetView.ts onEffectAdded: the add list closes, and the next draw opens the effect that is new. */
  private onEffectAdded(programId: string): void {
    const prev = this.findEquipped(programId);
    this.pendingExpandEffect = { programId, known: new Set(prev ? prev.effects.map((e) => e.effectKey) : []) };
    this.ui.openAddEffects.delete(programId);
    this.ui.familyFilter.delete(`add:${programId}`);
  }

  /** sheetView.ts onSelectorApplied: the Program's open trays close. */
  private onSelectorApplied(programId: string): void {
    for (const k of [...this.ui.openSelectors]) if (k.startsWith(`sel:${programId}:`)) this.ui.openSelectors.delete(k);
  }

  /** sheetView.ts findEquipped. */
  private findEquipped(programId: string): EquippedProgramView | null {
    const vm = this.drawn;
    if (!vm) return null;
    for (const s of vm.programSlots) if (s.kind === "equipped" && s.programId === programId) return s;
    for (const p of vm.passives) if (p.programId === programId) return p;
    return null;
  }

  /** An intent of the interface (view/intents.h): the shop's sheet, the scoreboard, the recap. Returns whether it was one. */
  intent(i: PlayerIntent, now: number): boolean {
    this.clock = now;
    if (intentType(i) === "SpeechStarted") {
      this.audio.speechStarted(now, i.serial as number, typeof i.seconds === "number" ? i.seconds : 0, typeof i.leadSilence === "number" ? i.leadSilence : 0);
      return true;
    }
    if (intentType(i) === "SpeechEnded") {
      this.audio.speechEnded(now, i.serial as number);
      return true;
    }
    if (intentType(i) === "VoiceDropped") {
      this.audio.voiceDropped(now, i.serial as number);
      return true;
    }
    if (intentType(i) === "AutoBuyToggle") {
      this.autoBuy?.toggle();
      return true;
    }
    // The advanced editor is a view of the open shop (shop.ts setEditor).
    if (this.shopOpen && this.editor.intent(i, now)) return true;
    if (this.shopOpen && this.editor.shown !== "Sheet" && intentType(i).startsWith("Shop") && intentType(i) !== "ShopToggle") return true;
    switch (intentType(i)) {
      case "ShopToggle": {
        const open = i.open !== false;
        if (open === this.shopOpen) return true;
        if (this.match.ended) return true;
        this.shopOpen = open;
        if (!open) this.checkout.clearRowError();
        if (!open) this.editor.intent({ type: "EditorOpen", open: false }, now);
        return true;
      }
      case "ShopSearch":
        this.ui.query = String(i.text ?? "");
        return true;
      case "ShopRowToggle":
        if (this.vm) toggleSheetRow(this.ui, this.vm, String(i.row), null);
        return true;
      case "ShopStep": {
        // sheetView.ts act / sheetHold.ts fire: the step under the key, unless it is locked or a purchase is on its way.
        const vm = this.vm;
        const self = this.lastView?.self;
        if (!vm || !self || !this.shopOpen) return true;
        const rowKey = String(i.row);
        const h = findSheetStep(vm, rowKey, i.up === false ? "down" : "up");
        if (!h || h.offer.lock) return true;
        this.take(h.offer, rowKey, h.slotIndex, h.spell, now);
        return true;
      }
      case "ShopRowChoice": {
        // A button or chip inside a row: the callback of sheetView.ts behind it. A sale or removal is the sheet's
        // `buy` (its button is disabled while the offer is locked); `Editor ›` opens the advanced editor on the Program.
        const vm = this.vm;
        if (!vm || !this.shopOpen) return true;
        const choice = findSheetChoice(vm, String(i.row), String(i.id ?? ""));
        if (!choice || applySheetChoice(this.ui, choice)) return true;
        if (choice.kind === "editor") this.openInEditor(choice.spell, now);
        else if (choice.kind === "buy" && !choice.offer.lock) this.take(choice.offer, choice.rowKey, undefined, undefined, now);
        return true;
      }
      case "ShopRowQuery":
        querySheetRow(this.ui, String(i.row), String(i.text ?? ""));
        return true;
      case "ScoreboardHeld":
        this.scoreboard = i.held === true && !this.match.ended;
        return true;
      case "RecapClose":
        if (this.recap) this.recap = { ...this.recap, model: null };
        return true;
      default:
        return false;
    }
  }

  /** One frame, after the match was stepped: the parts `hud` and `shop`. */
  frame(fr: MatchFrame, now: number): { hud: Json; shop: Json; editor: Json; audio: Json; camps: Json[] } {
    const m = this.match;
    const { view, shown, presented } = fr;
    this.lastView = view;
    this.clock = now;
    const selfId = view.self.id;
    for (const text of this.notices.splice(0)) this.toast(text, now);
    for (const v of fr.arrived) this.audio.onView(now, v);
    for (const v of fr.observed) {
      this.observe(v, now);
    }
    // ---- Beats (game.ts onView and processEvents, the parts that speak to the HUD and the shop).
    for (const b of fr.beats) {
      if (b.kind === "toast") {
        // game.ts showChargeWait: the line of a charge on its way is read anew in every frame it shows.
        const waiting = b.chargeWait;
        if (waiting !== undefined) this.message = showMessage(this.message, () => m.chargeWait(waiting)?.message ?? "", now);
        else this.toast(b.text, now);
        continue;
      }
      if (b.kind === "castStart") this.audio.onOwnCast(now, b.info, b.fromX, b.fromY, b.target);
      if (b.kind === "castStart") this.announce(b.slot, b.info, b.stage, now);
      if (b.kind === "attackRelease" && fr.self) this.audio.onOwnAttack(now, fr.self.x, fr.self.y, view.self.attackRange, b.target, b.melee);
      if (b.kind === "ownRespawn") this.audio.onOwnRespawn(now);
      if (b.kind !== "event") continue;
      const ev = b.ev;
      if (ev.type === "purchase" || ev.type === "quote" || (ev.type === "rejected" && ev.command === "commit")) {
        // game.ts onView: the shop's events are told at once, to the shop, to auto-buy and to the sound.
        this.shopEvent(ev, view, now);
        this.autoBuy?.onEvent(ev, view.self.credits, now);
        this.audio.onShopEvent(now, ev.type === "purchase" ? "purchase" : ev.type === "quote" && ev.ok ? "quote_ok" : "insufficient");
        continue;
      }
      if (ev.type === "rejected") continue;
      this.audio.onEvent(now, ev, selfId, view.team, b.predicted);
      if (ev.type === "kill") this.audio.onKill(now, ev, view.team);
      // combatFeedback.ts damage and heal: the numbers that rise.
      if (ev.type === "damage" && this.damageNumbers) {
        const target = m.lastPos.get(ev.target);
        const total = ev.amount + (ev.absorbed ?? 0);
        if (target && total > 0) {
          const source = ev.attacker === null ? undefined : m.lastPos.get(ev.attacker);
          const priority = hitPriority(selfId, ev.attacker, ev.target, target.kind === "operative" || source?.kind === "operative");
          const impact = hitScale(total, target.maxIntegrity, priority, this.reducedMotion, ev.critical);
          const receipt = { target: ev.target, source: ev.attacker, x: target.x, y: target.y, h: heightOf(target) + 0.72, heavy: impact.heavy, priority, program: ev.program };
          const kind = ev.critical ? "crit" : ev.sourceKind === "dot" ? "tick" : ev.sourceKind === "program" ? "program" : "basic";
          this.numbers.add({ ...receipt, kind, amount: ev.target === selfId ? b.shown : ev.amount }, now);
          if (ev.absorbed) this.numbers.add({ ...receipt, kind: "shield", amount: ev.absorbed }, now);
        }
      }
      if (ev.type === "heal" && this.damageNumbers) {
        const target = m.lastPos.get(ev.target);
        if (target) this.numbers.add({ target: ev.target, ...healAttribution(selfId, ev.target, ev.source ?? undefined), kind: "heal", amount: ev.amount, x: target.x, y: target.y, h: heightOf(target) + 0.72, heavy: ev.amount >= target.maxIntegrity * 0.15 }, now);
      }
      if (ev.type === "kill") {
        this.feed.push({ line: killFeedModel(ev, this.start.roster), until: now + KILL_FEED_MS });
        if (this.feed.length > KILL_FEED_LINES) this.feed.shift();
        if (ev.victimSeat === this.start.seat) this.killer = ev.killerSeat >= 0 ? (this.start.roster[ev.killerSeat]?.name ?? null) : "the defenses";
      }
      if (ev.type === "objective") {
        for (const a of announcementsOf([ev], view.team, this.start.map)) {
          this.enqueue({ text: a.text, team: a.team, priority: 2 }, now);
          this.pings.push({ x: a.at.x, y: a.at.y, team: a.team as TeamName | null, at: now });
        }
      }
    }
    while (this.feed.length > 0 && this.feed[0].until <= now) this.feed.shift();

    // ---- The shop (shop.ts update), before the HUD asks whether something can be afforded.
    // Auto-buy waits for the clock (Match.live): a commit during the loading is refused by the server, and its
    // back-off (1.5 s doubling to 12 s) would then buy only seconds into the match, when the player may have left
    // the base. The browser, whose loading was short, asked at once.
    if (m.live) this.autoBuy?.onView(view.self, !!this.checkout.pending, now);
    this.checkout.tick(now);
    const self = view.self;
    const installed = this.checkout.installed;
    if (installed && self.revision > installed.revision) {
      // The new Program moves from the first free key to the key it was bought on.
      const place = installed.placement;
      if (place) {
        const slots = m.slots;
        const assigned = slots.indexOf(place.id);
        if (assigned >= 0 && slots[place.index] === null) {
          slots[assigned] = null;
          slots[place.index] = place.id;
        }
        this.onProgramInstalled(place.index, false);
      } else if (installed.rowKey?.startsWith("padd:")) {
        this.onProgramInstalled(undefined, true);
      } else if (installed.rowKey?.startsWith("badd:")) {
        const programId = installed.rowKey.split(":")[1];
        if (programId) this.onEffectAdded(programId);
      } else if (installed.rowKey?.startsWith("radd:")) {
        // sheetView.ts onRechargeAdded.
        const programId = installed.rowKey.split(":")[1];
        if (programId) this.ui.openRechargeAdd.delete(programId);
      } else if (installed.rowKey?.startsWith("selopt:")) {
        const programId = installed.rowKey.split(":")[1];
        if (programId) this.onSelectorApplied(programId);
      }
      this.checkout.installed = null;
      if (!this.shopOpen) this.toast(this.checkout.message, now);
    }
    const busy = !!this.checkout.pending;
    const quote = (b: BuildRequest, amount: number, field?: "price" | "refund") => this.checkout.price(b, self.revision, amount, field);
    const affordable = self.inBase && self.canShop && canAffordPurchase(this.planFor(self), self, busy, (build, estimate) => this.checkout.price(build, self.revision, estimate));
    let shop: Json = { open: false, affordable, canShop: self.canShop, status: this.checkout.message, bad: this.checkout.bad, phase: this.checkout.pending?.phase ?? "idle" };
    if (this.shopOpen) {
      const sellLocks = remainingSellLocks(view, this.start.tickRate);
      const wallet = { canShop: self.canShop, credits: self.credits, sellLocks };
      const activeFeedback = this.checkout.feedback;
      const freshFeedback = activeFeedback && now - activeFeedback.at < FEEDBACK_MS ? activeFeedback : null;
      const model = characterModel(this.planFor(self), wallet, busy, quote);
      const keyOf = (index: number) => keyLabel(`program${index + 1}`);
      let vm = buildSheetViewModel(model, keyOf, keyLabel("uplink"), this.ui, freshFeedback, this.checkout.rowError);
      const sheetShown = this.editor.shown === "Sheet";
      if (this.pendingExpandEffect && sheetShown) {
        // sheetView.ts draw (shop.ts draws the sheet while the editor is not shown): the effects a purchase added are opened.
        const { programId, known } = this.pendingExpandEffect;
        this.pendingExpandEffect = null;
        const eq = [...vm.programSlots, ...vm.passives].find((s) => s.kind === "equipped" && s.programId === programId);
        if (eq && eq.kind === "equipped") {
          let added = false;
          for (const e of eq.effects) {
            if (!known.has(e.effectKey)) {
              this.ui.expandedEffects.add(e.effectKey);
              added = true;
            }
          }
          if (added) vm = buildSheetViewModel(model, keyOf, keyLabel("uplink"), this.ui, freshFeedback, this.checkout.rowError);
        }
      }
      this.vm = vm;
      if (sheetShown) this.drawn = vm;
      if (this.editor.shown !== "Sheet") this.editor.update(view, busy, quote, sellLocks, this.checkout.rowError);
      shop = { ...shop, open: true, view: this.editor.shown, access: self.canShop ? "Shop open" : "Return to base or buy while offline", credits: self.credits, query: this.ui.query, sheet: plain(this.vm) as Json, art: sheetArt(this.vm, this.visuals) };
    } else {
      this.vm = null;
    }

    // ---- The HUD (hud.ts update and objectives, recap.ts, minimap.ts).
    const ownHp = fr.self ? fr.self.integrity : presented.self.integrity;
    const ownConcealed = fr.self ? fr.self.concealed : view.self.hidden;
    this.worldState = worldStateFromView(shown, this.start.map, this.campMemory, this.objRules, (x, y) => m.fog.at(x, y) > 0.5);
    this.queue = advanceAnnouncements(this.queue, now);
    this.pings = this.pings.filter((p) => now - p.at < 2400);
    if (now - this.minimapAt > MINIMAP_MS) {
      this.minimapAt = now;
      this.minimap = plain(minimapModel(view, fr.self ? { x: fr.self.x, y: fr.self.y } : null, [], minimapMarks(this.worldState, this.start.tickRate), this.pings, now));
    }
    this.recapStep(view, shown, selfId);
    if (view.self.alive) this.killer = null;
    const relay = relayModel(view, this.objRules);
    this.numbers.expire(now);
    // The action bar (actionbar.ts update, game.ts slotStatus).
    const status = (id: string): SlotStatus => {
      const charges = m.chargesOf(id);
      const info = m.ownProgram(view, id);
      if (!info) return { lock: null, charges };
      const st = m.stageNow(id, info);
      const stage = st.stage > 0 ? { next: st.stage + 1, of: st.of, left: st.left / this.start.tickRate, total: st.total / this.start.tickRate } : null;
      const lock = m.slotLock(id, info, view, st.stage) as SlotLock;
      const chargeWait = lock === "noCharge" && id !== m.uplinkId ? chargeWaitModel(info, view.self.programs.find((program) => program.id === id), view.self.effects, this.start.tickRate) : null;
      return { lock, charges, stage, chargeWait };
    };
    const flashes: number[] = [];
    for (let slot = 0; slot <= UPLINK_SLOT; slot++) flashes.push((m.castAt.get(slot) ?? -Infinity) + FLASH_MS);
    const bar = actionBarModel(view.self, m.slots, m.book.uplink?.def ?? null, m.shiftHeld ? 1 : 0, (action) => keyLabel(action), this.visuals, status, fr.aim ? fr.aim.slot : -1, flashes, now, -1);
    this.audio.onFrame(now, view, shown, fr.others.map((o) => o.state), fr.renderTick, this.worldState, fr.self ? fr.self.x : view.self.x, fr.self ? fr.self.y : view.self.y, 1);
    this.audio.submittedFrame(now);
    if (this.autoBuy) shop = { ...shop, autoBuy: { name: this.autoBuy.name, label: this.autoBuy.label, paused: this.autoBuy.paused, done: this.autoBuy.done } };
    // The first-match guides (game.ts frame; hud.ts transientSurface: the field is the surface).
    const fieldOpen = !m.ended && !this.shopOpen && !this.scoreboard;
    const previewSlot = fr.aim && fieldOpen && view.self.alive && fr.aim.result.shapes.length > 0 ? fr.aim.slot : null;
    const cutIn = this.cutIn && now - this.cutIn.since < (this.cutIn.full ? CUT_IN_MS : CUT_IN_BADGE_MS) ? this.cutIn : null;
    const hud: Json = {
      clock: formatClock(shown.timeSeconds).padStart(5, "0"),
      strip: plain(teamStripModel(presented, this.start, this.observedRespawns)),
      panel: plain(operativeModel({ ...view.self, integrity: ownHp, hidden: ownConcealed }, presented.self.credits, this.start.tickRate)),
      buffs: plain(buffModels(view.self, this.objRules)),
      relay: relay ? plain(relay) : null,
      banner: this.queue.active ? plain(this.queue.active.banner) : null,
      toast: visibleMessage(this.message, now),
      killFeed: this.feed.map((f) => plain(f.line)),
      scoreboard: this.scoreboard ? plain(scoreboardModel(view, this.start.roster, this.visuals)) : null,
      result: m.ended ? { model: plain(resultModel(view)), board: plain(scoreboardModel(view, this.start.roster, this.visuals)) } : null,
      minimap: this.minimap,
      recap: this.recap && this.recapOffline ? { killer: this.recap.killer, model: this.recap.model } : null,
      bar: plain(bar),
      numbers: this.numbers.labels.map((label) => ({ ...(plain(label) as Json), text: numberText(label) })),
      controls: plain(controlsModel(keyLabel as never)),
      cursor: m.aMode ? "AttackMove" : fr.aim ? "Aim" : fr.hovered !== null && fr.hovered.team !== view.team && fr.hovered.attackable ? "Attack" : "None",
      shopKey: keyLabel("shop"),
      affordable,
      guides: m.guides ? m.guides.frame(view.self, { x: m.predictor.visualX, y: m.predictor.visualY }, fieldOpen, previewSlot, keyLabel) : [],
      cutIn: cutIn ? { shown: true, full: cutIn.full, figure: cutIn.figure, tag: cutIn.tag, title: cutIn.title, relation: "Self", since: cutIn.since } : null,
    };
    const editor = this.shopOpen ? (this.editor.frame(now).editor as Json) : { view: "Sheet", programs: [], canAdd: false, draft: null };
    // The neutral camps as the team remembers them (entities.h Camp; objectiveLayer.ts draws a camp that waits for
    // its first spawn like a cleared one, with the time it comes).
    const camps = this.worldState.camps.map((c, index) => ({
      id: c.id,
      type: c.type,
      buff: this.start.map.camps[index]?.buff ?? "",
      pos: { x: Math.fround(c.x), y: Math.fround(c.y) },
      state: c.phase === "up" || c.phase === "fighting" ? "Up" : c.phase === "unknown" ? "Unknown" : "Cleared",
      respawnAt: (c.phase === "cleared" || c.phase === "waiting") && c.respawnTick !== null ? c.respawnTick / this.start.tickRate : 0,
    }));
    return { hud, shop, editor, audio: plain(this.audio.frame(now)) as Json, camps };
  }

  /** recap.ts record and update. */
  private recapStep(view: PlayerView, shown: PlayerView, selfId: number): void {
    if (view !== this.recapSeen) {
      this.recapSeen = view;
      const events = view.events;
      if (this.recapWasAlive || view.self.alive || events.some((ev) => ev.type === "damage" && ev.target === selfId)) {
        const previous = view.self.alive && !this.recapWasAlive ? [] : this.hits;
        this.hits = recentHits(previous, view, this.start.roster, events, this.start.tickRate);
      }
      this.recapWasAlive = view.self.alive;
    }
    const killer = this.killer;
    if (!shown.self.alive && !this.recapOffline) {
      this.recapOffline = true;
      this.recap = { killer: killer ?? "", rows: this.hits.slice(), model: plain(recapModel(this.hits, shown.tick, this.start.tickRate)) };
      return;
    }
    if (shown.self.alive && this.recapOffline) {
      this.recapOffline = false;
      return;
    }
    if (!this.recapOffline || !this.recap) return;
    if (killer && !this.recap.killer) this.recap.killer = killer;
    // A drawn death can lead the last view that carries its damage events.
    if (!this.recapWasAlive && this.hits.at(-1) !== this.recap.rows.at(-1)) {
      this.recap.rows = this.hits.slice();
      if (this.recap.model !== null) this.recap.model = plain(recapModel(this.hits, shown.tick, this.start.tickRate));
    }
  }

  private recapSeen: PlayerView | null = null;
}

export { UPLINK_SLOT };
