// One match without pictures: the reference of native/client/match/. It is packages/client/src/game/game.ts with
// everything that draws taken out: views in, the clock, the prediction of the own Operative, of its basic attack
// and of its casts, the queue of what happens at render time, orders and casts out of intents. What game.ts
// handed to three.js, to the DOM and to the sound engine leaves here as state of the frame (frame.ts) or as a
// beat. The order of statements inside a function is game.ts's, so that both can be read side by side; the name
// of the function in game.ts stands in each comment.
//
// Not here, on purpose: the clip timing of single figures (basicAttackSync.ts, sudoAttackSync.ts,
// omaTimingSync.ts, the `omaCasts` of game.ts). The seam gives the rules' release times; lining a clip up with
// them is the Figures module's (native/client/view/README.md, rule 5).
import type { Command, EntityView, MatchStart, PlayerView, ServerMessage, StructureView, TeamName, ViewEvent, ViewMessage } from "@cyberlane/protocol";
import { effectTick, ViewDecoder } from "@cyberlane/protocol";
import type { ActionKind } from "../../../packages/client/src/game/actionGate.ts";
import { ActionGate } from "../../../packages/client/src/game/actionGate.ts";
import type { AimResult, AimUnit } from "../../../packages/client/src/game/castAim.ts";
import { aimCast, CAST_REASON_TEXT, readiness } from "../../../packages/client/src/game/castAim.ts";
import type { DrawnUnit } from "../../../packages/client/src/game/castPredict.ts";
import { CastPredictor } from "../../../packages/client/src/game/castPredict.ts";
import type { QueuedCast } from "../../../packages/client/src/game/castQueue.ts";
import { CastQueue } from "../../../packages/client/src/game/castQueue.ts";
import { detectOwnRelocation, type OwnMotionSample } from "../../../packages/client/src/game/cameraFocus.ts";
import { ConcealDisplay } from "../../../packages/client/src/game/concealModel.ts";
import { contactIntegrity, meterLoss } from "../../../packages/client/src/game/contactIntegrity.ts";
import { ContactViews } from "../../../packages/client/src/game/contactViews.ts";
import { dashTravel, directStrike, interruptingContact, pendingDamage, waitForDashContact } from "../../../packages/client/src/game/dashContact.ts";
import { FogField, relayArea } from "../../../packages/client/src/game/fog.ts";
import { chargeWaitModel, type ChargeWait } from "../../../packages/client/src/game/guide/chargeWaitModel.ts";
import { emptySlotMessage } from "../../../packages/client/src/game/guide/emptySlotModel.ts";
import type { HoloShape, HoloStyle } from "../../../packages/client/src/game/holograms.ts";
import { assignSlots } from "../../../packages/client/src/game/hud/actionBarModel.ts";
import { Nav } from "../../../packages/client/src/game/nav.ts";
import { followAttackMove, OrderGate } from "../../../packages/client/src/game/orderGate.ts";
import type { TargetInfo } from "../../../packages/client/src/game/predict.ts";
import { Predictor } from "../../../packages/client/src/game/predict.ts";
import type { EntityState, Interpolated } from "../../../packages/client/src/game/timeline.ts";
import { interpolate, Timeline } from "../../../packages/client/src/game/timeline.ts";
import { channelLook, uplinkChoice } from "../../../packages/client/src/game/uplink.ts";
import { AttackFlights } from "../../../packages/client/src/game/vfxAttackFlight.ts";
import { droneLastHitReward } from "../../../packages/client/src/game/vfxLastHitModel.ts";
import { ShotContacts } from "../../../packages/client/src/game/vfxShotContacts.ts";
import { PROGRAM_SLOTS } from "../../../packages/client/src/keybindings.ts";
import type { ProgramInfo } from "../../../packages/client/src/programs/model.ts";
import { ProgramBook } from "../../../packages/client/src/programs/model.ts";
import type { Guides } from "./guides.ts";
import { stillFighting } from "../../../packages/client/src/audio/matchEnd.ts";

/** What the match needs of the connection (session/connection). */
export interface MatchLink {
  command(cmd: Command): number;
  reserve(): number;
  commandAs(n: number, cmd: Command): void;
}

/** The settings a match reads (settings.ts). */
export interface MatchSettings {
  attackMoveClick: boolean;
  lastHitMarker: boolean;
}

/** Something that can be ordered at: a unit in the view or a structure (game.ts, Pickable). */
export interface Pickable {
  id: number;
  x: number;
  y: number;
  radius: number;
  team: TeamName | "N";
  kind: string;
  /** May be attacked right now (alive, vulnerable, not a placeholder). */
  attackable: boolean;
}

/** A body as last drawn (game.ts, lastPos). */
export interface DrawnBody {
  x: number;
  y: number;
  radius: number;
  team: TeamName | "N";
  kind: string;
  subtype: string;
  maxIntegrity: number;
}

/** A view event waiting for the render time to reach it (game.ts, ScheduledEvent). */
export interface ScheduledEvent {
  tick: number;
  ev: ViewEvent;
  dashDeadline?: number;
  interruptContact?: { tick: number };
  /** A direct strike: the tick its tracer leaves the attacker. */
  tracer?: { start: number };
  /** An own attack that a predicted shot already showed. */
  predicted?: boolean;
  /** An own cast that a prediction already shows: its wind-up is not shown a second time. */
  predictedCast?: boolean;
}

interface HeldAction {
  n: number;
  cmd: Command;
}

interface SentCast {
  n: number;
  slot: number;
  program: string;
  at: number;
  seq: number | null;
  seen: boolean;
  /** The queued cast it came from: refused as out of range, it is queued again (twice at most). */
  queued?: QueuedCast;
}

/** A beat of the frame, before it is given the seam's shape (frame.ts). `at` is in ticks on the display clock. */
export type MatchBeat =
  | { kind: "event"; at: number; ev: ViewEvent; predicted: boolean; shown: number }
  | { kind: "attackWindup"; at: number; target: number; releaseAt: number }
  | { kind: "attackRelease"; at: number; target: number; shot: number; impactAt: number; melee: boolean }
  | { kind: "castStart"; at: number; n: number; slot: number; info: ProgramInfo; stage: number; target: number | null; fromX: number; fromY: number; toX: number; toY: number; releaseAt: number }
  | { kind: "retracted"; at: number; n: number }
  | { kind: "relocation"; at: number; fromX: number; fromY: number; toX: number; toY: number }
  | { kind: "ownDown"; at: number; x: number; y: number }
  | { kind: "ownRespawn"; at: number; x: number; y: number }
  | { kind: "toast"; at: number; text: string; chargeWait?: string };

/** What castPredict.ts draws in a frame: the own casts ahead of the server. */
export interface PredictedShape {
  shape: HoloShape;
  style: HoloStyle;
}

/** Everything the frame builder reads of one stepped frame (frame.ts turns it into the seam's Frame). */
export interface MatchFrame {
  view: PlayerView;
  /** The view the picture stands in (structures as at contact), and the two around the render time. */
  shown: PlayerView;
  /** The view whose events have reached the picture (contactViews.ts), and the views that reached it in this frame, in order. */
  presented: PlayerView;
  observed: PlayerView[];
  /** The views that arrived from the server since the frame before, in order. */
  arrived: PlayerView[];
  ip: Interpolated | null;
  est: number;
  renderTick: number;
  /** Everything drawn that is not the own Operative, as interpolated (hidden ones and covered shots left out). */
  others: { state: EntityState; integrity: number }[];
  /** The own Operative as drawn, or null while it is offline. */
  self: { x: number; y: number; facingX: number; facingY: number; integrity: number; concealed: boolean } | null;
  hovered: Pickable | null;
  aim: { slot: number; result: AimResult } | null;
  queued: { slot: number; target: number; range: number } | null;
  predicted: PredictedShape[];
  beats: MatchBeat[];
  /** The Program in each slot of the action bar, and what the bar counts with. */
  slots: (string | null)[];
}

const REJECT_TEXT: Record<string, string> = {
  notVisible: "Target not visible",
  unreachable: "Cannot get there",
  invulnerable: "Target is invulnerable",
  friendly: "Cannot attack allies",
  ownDroneNeedsAllowOwn: "Own Drones only with attack-move",
  notImplemented: "Not in play yet",
  notInBase: "Shop only in base or while offline",
  insufficientCredits: "Not enough Credits",
  dead: "Offline",
  self: "Cannot attack yourself",
};

/** Predicted own basic shots are told apart from projectile entities by ids above every entity id. */
export const OWN_SHOT_ID = 1_000_000_000;
/** The slot of the Uplink every Operative holds (actionbar.ts, UPLINK_SLOT). */
export const UPLINK_SLOT = PROGRAM_SLOTS;
/** A held right button gives a new move at most this often, and only after the pointer moved this far (game.ts, frame). */
const HELD_MOVE_MS = 110;
const HELD_MOVE_DISTANCE = 0.4;
/** A unit this close to the own Operative's edge is struck, not shot at (game.ts). */
const MELEE_REACH = 1.2;

export class Match {
  readonly match: MatchStart;
  readonly nav: Nav;
  readonly fog: FogField;
  readonly timeline: Timeline;
  readonly predictor: Predictor;
  readonly book: ProgramBook;
  readonly attackPred: AttackFlights;
  readonly castPred: CastPredictor;
  readonly castQueue = new CastQueue();
  readonly lastPos = new Map<number, DrawnBody>();
  readonly hidden = new Set<number>();
  latest: PlayerView | null = null;
  queue: ScheduledEvent[] = [];
  /** True once the end of the match was seen: no order goes out any more. */
  ended = false;
  /** The clock runs: orders are taken (game.ts, live). */
  live = false;
  aMode = false;
  shiftHeld = false;
  /** Where the last move or attack-move of the hand points, and when it was given (ms). */
  orderPoint: { x: number; y: number; at: number; kind: "move" | "attackMove" | "refused" } | null = null;
  /** The unit or structure the hand's last order attacks, and when it was given (ms): game.ts effects.attackMarker. The last order's marker is the one shown. */
  orderTarget: { id: number; at: number } | null = null;
  /** Slot whose cast went out last, and when (ms): the bar flashes. */
  readonly castAt = new Map<number, number>();
  slots: (string | null)[] = new Array<string | null>(PROGRAM_SLOTS).fill(null);
  /** The first-match guides, which hear of orders, acknowledgements and views (the session sets them). */
  guides: Guides | null = null;

  private readonly link: MatchLink;
  private readonly settings: MatchSettings;
  private readonly decoder = new ViewDecoder();
  private readonly shotContacts = new ShotContacts();
  private readonly contactViews = new ContactViews<PlayerView>();
  private readonly gate: ActionGate;
  private readonly orders = new OrderGate();
  private readonly conceal = new ConcealDisplay();
  private readonly revealTicks: number;
  private heldCast: HeldAction | null = null;
  private heldAttack: HeldAction | null = null;
  private readonly actionCmds = new Map<number, Command>();
  private orderStamp = 0;
  private readonly deadUnits = new Set<number>();
  private statesNow = new Map<number, EntityState>();
  private readonly predictedStage = new Map<string, { stage: number; until: number; windowEnd: number; total: number; validUntil: number }>();
  private readonly foreign = new Set<number>();
  private origin: "hand" | "script" | "resume" = "hand";
  private aiming: { slot: number; info: ProgramInfo } | null = null;
  private readonly sentCasts: SentCast[] = [];
  private readonly spent = new Map<string, { charges: number; until: number }>();
  private readonly nOfSeq = new Map<number, number>();
  private readonly seqOfN = new Map<number, number>();
  private wasAlive: boolean | null = null;
  private lastOwnServer: OwnMotionSample | null = null;
  private fogFirst = true;
  private goAt = Infinity;
  private heldMove: { lastX: number; lastY: number; at: number } | null = null;
  private pointer: { x: number; y: number; hovered: number | null; onMap: boolean } | null = null;
  private hovered: Pickable | null = null;
  private renderTick = 0;
  private slotRevision = -1;
  private beats: MatchBeat[] = [];
  private arrived: PlayerView[] = [];
  private now = 0;

  constructor(match: MatchStart, link: MatchLink, settings: MatchSettings) {
    this.match = match;
    this.link = link;
    this.settings = settings;
    const m = match;
    this.nav = new Nav(m.map, m.balance, m.team);
    const relayRules = m.balance.objectives.relay;
    this.fog = new FogField(this.nav, m.map.width, m.map.height, relayArea(m.map, relayRules?.visionTags, relayRules?.implemented !== false));
    this.timeline = new Timeline(m.tickRate, m.windowTicks);
    this.predictor = new Predictor(this.nav);
    this.book = new ProgramBook(m.balance);
    this.attackPred = new AttackFlights(m.balance.operative.attack.projectileSpeed, m.windowTicks, m.tickRate);
    this.castPred = new CastPredictor({
      tickRate: m.tickRate,
      windowTicks: m.windowTicks,
      lineClear: (ax, ay, bx, by) => this.nav.lineOfSight(ax, ay, bx, by),
      width: m.map.width,
      height: m.map.height,
    });
    this.gate = new ActionGate(m.windowTicks);
    this.revealTicks = Math.round((m.balance.operative.revealAfterActSeconds ?? 2) * m.tickRate);
  }

  /** game.ts startClock: the clock starts at `at` (ms); `anchored`: the views' tick 0 falls on it. */
  startClock(at: number, anchored: boolean): void {
    this.goAt = at;
    if (anchored) this.timeline.anchor(0, at);
  }

  get lastHitMarker(): boolean {
    return this.settings.lastHitMarker;
  }

  get uplinkId(): string | null {
    return this.book.uplink?.def.id ?? null;
  }

  slotOf(id: string): number {
    return id === this.uplinkId ? UPLINK_SLOT : this.slots.indexOf(id);
  }

  // -------------------------------------------------------------------------------------------------------------
  // Messages

  /** game.ts onMessage. */
  onMessage(msg: ServerMessage, now: number): void {
    this.now = now;
    if (msg.t === "view") this.onView(msg, now);
    else if (msg.t === "ack") {
      const applies = effectTick(msg.w, this.match.windowTicks);
      this.guides?.ack(msg.n, applies, msg.q);
      this.predictor.ack(msg.n, applies, msg.q);
      this.orders.ack(msg.n, applies);
      this.castPred.ack(msg.n, applies, msg.w);
      this.seqOfN.set(msg.n, msg.q);
      this.nOfSeq.set(msg.q, msg.n);
      if (this.nOfSeq.size > 400) this.nOfSeq.delete(this.nOfSeq.keys().next().value as number);
      if (this.seqOfN.size > 400) this.seqOfN.delete(this.seqOfN.keys().next().value as number);
      for (const c of this.sentCasts) if (c.n === msg.n) c.seq = msg.q;
      for (const d of this.gate.ack(msg.n, msg.w)) this.actionDropped(d.n, d.kind);
      this.flushHeld();
    } else if (msg.t === "error" && msg.n !== undefined) {
      this.predictor.refused(msg.n);
      this.orders.forget(msg.n);
      this.attackPred.refused(msg.n, now);
      this.gate.forget(msg.n);
      this.castRefused(msg.n, msg.code === "rateLimited" ? "Too many commands" : "Command refused");
      if (msg.code === "rateLimited" && !this.foreign.has(msg.n)) this.toast("Too many commands");
    } else if (msg.t === "start") {
      // Reconnected: a full view follows.
      this.decoder.reset();
    }
  }

  /** game.ts onView. */
  private onView(msg: ViewMessage, now: number): void {
    const view = this.decoder.apply(msg);
    if (!view) return;
    this.arrived.push(view);
    this.shotContacts.observe(this.latest, view);
    this.timeline.push(view, now);
    this.guides?.onView(this.latest, view);
    this.latest = view;
    this.predictor.onView(view);
    this.fog.compute(view);
    if (this.fogFirst) {
      this.fog.ease(0, true);
      this.fogFirst = false;
    }
    // The own figure falls when the view says so (the death event at render time comes later) and gets up when
    // the view brings it back.
    if (this.wasAlive === true && !view.self.alive) this.beats.push({ kind: "ownDown", at: view.tick, x: view.self.x, y: view.self.y });
    if (this.wasAlive === false && view.self.alive) this.beats.push({ kind: "ownRespawn", at: view.tick, x: view.self.x, y: view.self.y });
    this.wasAlive = view.self.alive;
    // One rule for all discontinuous relocations (Uplink, respawn, teleports, swaps, portals, rewinds).
    const ownSample: OwnMotionSample = { tick: view.tick, x: view.self.x, y: view.self.y, alive: view.self.alive };
    const relocation = detectOwnRelocation(this.lastOwnServer, ownSample, this.match.tickRate);
    this.lastOwnServer = ownSample;
    if (relocation) this.beats.push({ kind: "relocation", at: view.tick, fromX: relocation.fromX, fromY: relocation.fromY, toX: relocation.toX, toY: relocation.toY });
    // Events: own feedback now, everything that shows in the world at render time.
    this.castPred.onView(view, this.timeline.now(now), now);
    this.gate.prune(this.timeline.now(now));
    const changes = view.events.filter((e) => e.type === "structure" && e.change !== "restored");
    this.contactViews.push(view, now, changes.length ? Math.max(...changes.map((e) => e.tick)) : view.tick);
    for (const ev of view.events) {
      if (ev.type === "death") {
        this.deadUnits.add(ev.entity);
        if (this.deadUnits.size > 200) this.deadUnits.delete(this.deadUnits.values().next().value as number);
      }
    }
    for (const ev of view.events) {
      if (ev.type === "rejected") {
        this.predictor.rejected(ev.seq);
        const n = this.nOfSeq.get(ev.seq);
        if (ev.command === "cast") {
          if (n !== undefined) this.castRefused(n, CAST_REASON_TEXT[ev.reason] ?? ev.reason, ev.reason);
          continue;
        }
        if (ev.command === "commit") {
          this.beats.push({ kind: "event", at: ev.tick, ev, predicted: false, shown: 0 });
          continue;
        }
        if ((ev.command === "attack" || ev.command === "attackMove") && n !== undefined) this.attackPred.refused(n, now);
        // A refusal of a script's command is the script's to read (it gets the same event), not a toast.
        const text = n !== undefined && this.foreign.has(n) ? undefined : REJECT_TEXT[ev.reason];
        if (text) this.toast(text);
        this.beats.push({ kind: "event", at: ev.tick, ev, predicted: false, shown: 0 });
        continue;
      }
      if (ev.type === "purchase" || ev.type === "quote") {
        // The shop's: told at once, not at render time.
        this.beats.push({ kind: "event", at: ev.tick, ev, predicted: false, shown: 0 });
        continue;
      }
      const s: ScheduledEvent = { tick: ev.tick, ev };
      if (ev.type === "damage" && ev.program && ev.attacker !== null && ev.sourceKind === "program") {
        const ip = this.timeline.at(ev.tick);
        const bodies = ip ? interpolate(ip) : [];
        const caster = bodies.find((b) => b.e.id === ev.attacker);
        const target = bodies.find((b) => b.e.id === ev.target);
        if (caster && target) {
          const info = this.infoOf(this.seatOf(ev.attacker), ev.program);
          const lethal = view.events.some((e) => e.type === "death" && e.entity === ev.target);
          if (directStrike(info)) {
            const dist = Math.hypot(target.x - caster.x, target.y - caster.y);
            const ticks = Math.min(0.18, dist / 44) * this.match.tickRate;
            if (!lethal) s.tick += ticks;
            s.tracer = { start: s.tick - ticks };
          } else if (!lethal) {
            const travel = dashTravel(info, { ...caster, radius: caster.e.radius }, { ...target, radius: target.e.radius });
            s.tick += travel * this.match.tickRate;
            if (travel > 0) s.dashDeadline = s.tick + this.timeline.windowTicks + 1;
          }
        }
      }
      if (ev.type === "death") {
        for (const queued of this.queue) {
          if (queued.ev.type === "damage" && queued.ev.target === ev.entity) {
            queued.tick = Math.min(queued.tick, ev.tick);
            delete queued.dashDeadline;
          }
        }
      }
      if (ev.type === "attack" && ev.attacker === view.self.id && this.attackPred.confirm(ev.target, ev.tick)) s.predicted = true;
      if (ev.type === "cast" && ev.caster === view.self.id) {
        if (ev.program !== this.uplinkId) this.guides?.ownCast();
        const c = this.sentCasts.find((x) => !x.seen && x.program === ev.program);
        if (c) c.seen = true;
        if (this.castPred.confirm(ev)) s.predictedCast = true;
      }
      if (ev.type === "damage" && ev.attacker === view.self.id && ev.sourceKind === "basicAttack") this.attackPred.scheduleHit(ev.target, ev.tick);
      if (ev.type === "damage" && ev.attacker === view.self.id && ev.sourceKind === "program" && ev.program) this.castPred.scheduleHit(ev.program, ev.target, ev.tick);
      this.queue.push(s);
    }
    for (const item of this.queue) {
      if (item.ev.type !== "castEnded" || item.ev.reason !== "interrupted") continue;
      if (this.ownProgram(view, item.ev.program)?.recall) {
        item.interruptContact ??= interruptingContact(this.queue, view.self.id, item.ev.tick);
        if (item.interruptContact) item.tick = item.interruptContact.tick;
      }
    }
    this.attackPred.onView(view);
    this.queue.sort((a, b) => a.tick - b.tick);
    this.followAttackMove(view);
    if (view.winner !== null) this.ended = true;
  }

  /** game.ts castRefused: the charge shown as spent comes back, and the reason is said. */
  private castRefused(n: number, text: string, reason?: string): void {
    if (this.castPred.takeBack(n, this.now)) this.beats.push({ kind: "retracted", at: this.estNow(), n });
    this.gate.forget(n);
    this.orders.forget(n);
    const i = this.sentCasts.findIndex((c) => c.n === n);
    if (i < 0) return;
    const c = this.sentCasts[i];
    this.sentCasts.splice(i, 1);
    this.predictedStage.delete(c.program);
    const s = this.spent.get(c.program);
    if (s) {
      s.charges = Math.max(0, s.charges - 1);
      if (s.charges === 0) this.spent.delete(c.program);
    }
    // A queued cast the core still found out of range (the unit walked on): walk on and try again.
    if (reason === "outOfRange" && c.queued && this.castQueue.requeue(c.queued, this.orderStamp)) return;
    if (!this.foreign.has(n)) this.toast(text);
  }

  /** game.ts followAttackMove: the attack-move's target choice is the core's; the prediction follows it. */
  private followAttackMove(view: PlayerView): void {
    const step = followAttackMove(view.self, view.tick, this.estNow(), this.orders, this.predictor);
    if (step?.kind === "attack") {
      this.predictor.adoptAttack(step.target);
      this.attackPred.setOrder(-1);
    } else if (step?.kind === "move") {
      this.predictor.adoptMove(step.x, step.y);
    } else if (step?.kind === "stand") {
      this.predictor.endOrder();
    }
  }

  // -------------------------------------------------------------------------------------------------------------
  // Orders

  private estNow(): number {
    return this.timeline.now(this.now);
  }

  private toast(text: string): void {
    this.beats.push({ kind: "toast", at: this.estNow(), text });
  }

  /** game.ts slotStatus, the part the charge countdown reads: how long until the Program `id` has a charge again, or null. */
  chargeWait(id: string): ChargeWait | null {
    const v = this.latest;
    const info = v ? this.ownProgram(v, id) : null;
    if (!v || !info) return null;
    const lock = this.slotLock(id, info, v, this.stageNow(id, info).stage);
    return lock === "noCharge" && id !== this.uplinkId ? chargeWaitModel(info, v.self.programs.find((program) => program.id === id), v.self.effects, this.match.tickRate) : null;
  }

  /** game.ts showChargeWait: a toast that counts down with the charge (the beat names the Program; its text is the line of this moment). */
  private showChargeWait(id: string): boolean {
    const text = this.chargeWait(id)?.message ?? "";
    if (!text) return false;
    this.beats.push({ kind: "toast", at: this.estNow(), text, chargeWait: id });
    return true;
  }

  private send(cmd: Command): number {
    const n = this.link.command(cmd);
    this.noteOrigin(n, cmd);
    return n;
  }

  /** A command of the shop or of auto-buy (game.ts hands `cmd => this.send(cmd)` to both). */
  sendCommand(cmd: Command): number {
    return this.send(cmd);
  }

  /** game.ts noteOrigin. */
  private noteOrigin(n: number, cmd: Command): void {
    if (cmd.type === "move" || cmd.type === "stop" || cmd.type === "attack" || cmd.type === "attackMove") this.orders.ordered(n, this.estNow());
    if (this.origin === "hand") return;
    this.foreign.add(n);
    if (this.foreign.size > 400) this.foreign.delete(this.foreign.values().next().value as number);
  }

  /**
   * game.ts foreignCommand: a command that does not come from the hand (the script's, or the hand's own earlier
   * order given again after a script's shot). It takes the hand's path without what belongs to a hand.
   */
  foreignCommand(cmd: Command, origin: "script" | "resume", now: number): number | null {
    this.now = now;
    const v = this.latest;
    if (!v || this.ended) return null;
    const before = this.origin;
    this.origin = origin;
    try {
      const est = this.estNow();
      switch (cmd.type) {
        case "move": {
          this.castPred.ownerActed(est);
          const n = this.send(cmd);
          if (v.self.alive) this.predictor.issueMove(n, cmd.x, cmd.y, est);
          return n;
        }
        case "stop": {
          this.castPred.ownerActed(est);
          const n = this.send(cmd);
          this.predictor.issueStop(n, est);
          this.attackPred.setOrder(n);
          return n;
        }
        case "attackMove": {
          this.castPred.ownerActed(est);
          const n = this.send(cmd);
          this.attackPred.setOrder(n);
          if (cmd.target !== undefined && this.lookup(cmd.target)) this.predictor.issueAttack(n, cmd.target, est);
          else if (v.self.alive) this.predictor.issueMove(n, cmd.x, cmd.y, est);
          return n;
        }
        case "attack": {
          this.castPred.ownerActed(est);
          const n = this.sendAction("attack", cmd);
          // The same order again (scripts repeat it until the shot leaves) keeps the prediction as it is.
          if (this.predictor.mode !== "attack" || this.predictor.target !== cmd.target) this.predictor.issueAttack(n, cmd.target, est);
          this.attackPred.setOrder(n);
          return n;
        }
        case "cast":
          return this.foreignCast(cmd, v);
        case "cancel": {
          this.castPred.ownerActed(est);
          return this.send(cmd);
        }
        default:
          // quote, commit: the shop's commands; nothing to predict.
          return this.send(cmd);
      }
    } finally {
      this.origin = before;
    }
  }

  /** game.ts foreignCast. */
  private foreignCast(cmd: Extract<Command, { type: "cast" }>, v: PlayerView): number {
    const info = this.ownProgram(v, cmd.program);
    if (!info || info.kind === "passive" || !v.self.alive) return this.sendAction("cast", cmd);
    const s = v.self;
    const stage = this.stageNow(info.id, info).stage;
    const found = cmd.target !== undefined ? this.lookup(cmd.target) : null;
    const target = cmd.target !== undefined && found ? { id: cmd.target, x: found.x, y: found.y, radius: found.radius, team: "", kind: "" } : null;
    const ready =
      readiness({
        info,
        sx: this.predictor.x,
        sy: this.predictor.y,
        selfId: s.id,
        selfRadius: s.radius,
        myTeam: v.team,
        cx: cmd.x ?? s.x,
        cy: cmd.y ?? s.y,
        hovered: null,
        charges: this.chargesOf(info.id),
        bandwidth: s.bandwidth,
        energy: s.energy,
        integrity: s.integrity,
        credits: s.credits,
        disabled: s.disabled,
        rooted: s.rooted,
        busy: this.busyNow(s),
        stage,
      }) === null && (cmd.target === undefined || target !== null);
    if (!ready) return this.sendAction("cast", cmd);
    return this.sendCast(this.slotOf(info.id), info, { cmd, reason: null, shapes: [], target }, stage);
  }

  /** game.ts sendAction: sends an action, or holds it while an own cast still waits for its window boundary. */
  private sendAction(kind: ActionKind, cmd: Command): number {
    const est = this.estNow();
    if (this.origin !== "hand" || (!this.gate.castOpen(est) && this.heldCast === null)) {
      const n = this.send(cmd);
      this.gate.note(n, kind, est);
      this.rememberAction(n, cmd);
      return n;
    }
    const n = this.link.reserve();
    this.noteOrigin(n, cmd);
    this.rememberAction(n, cmd);
    if (kind === "cast") {
      if (this.heldCast) this.castRefused(this.heldCast.n, "Replaced by the next cast");
      this.heldCast = { n, cmd };
    } else {
      this.dropHeldAttack();
      this.heldAttack = { n, cmd };
    }
    return n;
  }

  private rememberAction(n: number, cmd: Command): void {
    this.actionCmds.set(n, cmd);
    if (this.actionCmds.size > 64) this.actionCmds.delete(this.actionCmds.keys().next().value as number);
  }

  /** game.ts flushHeld: the cast once no earlier cast waits, the attack after it. */
  private flushHeld(): void {
    const est = this.estNow();
    if (this.heldCast && !this.gate.castOpen(est)) {
      const h = this.heldCast;
      this.heldCast = null;
      this.link.commandAs(h.n, h.cmd);
      this.gate.note(h.n, "cast", est);
    }
    if (this.heldAttack && !this.heldCast && !this.gate.castOpen(est)) {
      const h = this.heldAttack;
      this.heldAttack = null;
      this.link.commandAs(h.n, h.cmd);
      this.gate.note(h.n, "attack", est);
    }
  }

  /** game.ts dropHeldAttack. */
  private dropHeldAttack(): void {
    const h = this.heldAttack;
    if (!h) return;
    this.heldAttack = null;
    this.predictor.refused(h.n);
    this.attackPred.refused(h.n, this.now);
  }

  /** game.ts actionDropped: the core dropped action `n` for a later action in the same window. */
  private actionDropped(n: number, kind: ActionKind): void {
    if (kind === "cast") {
      this.castRefused(n, "Replaced by a later order in the same moment");
      return;
    }
    const cmd = this.actionCmds.get(n);
    if (!cmd || this.attackPred.currentOrder !== n || this.heldAttack) return;
    const again = this.link.reserve();
    this.predictor.renumber(n, again);
    this.attackPred.renumber(n, again);
    this.rememberAction(again, cmd);
    this.heldAttack = { n: again, cmd };
  }

  /** game.ts orderMove. Points inside walls snap to the nearest place the server will route to. */
  private orderMove(x: number, y: number, marker: boolean, internal = false): void {
    const v = this.latest;
    if (!v || !v.self.alive) return;
    const p = this.nav.reachable(this.predictor.x, this.predictor.y, x, y, this.predictor.radius);
    if (!p) {
      if (marker) {
        this.orderPoint = { x, y, at: this.now, kind: "refused" };
        this.orderTarget = null;
      }
      return;
    }
    // A move of the player's own ends a queued cast; the walk into range of that cast does not.
    if (!internal) {
      this.movementOrdered();
      this.guides?.laneOrdered(v.self);
    }
    const n = this.send({ type: "move", x: p.x, y: p.y });
    // The walk is the order in force: an attack the core dropped for a cast is not sent again behind it.
    this.attackPred.setOrder(n);
    const routed = this.predictor.issueMove(n, p.x, p.y, this.estNow());
    if (!internal && routed) this.guides?.moveOrdered(n, this.predictor.route);
    if (marker) {
      this.orderPoint = { x: p.x, y: p.y, at: this.now, kind: "move" };
      this.orderTarget = null;
    }
  }

  /** game.ts orderAttack. */
  private orderAttack(target: Pickable, allowOwn: boolean): void {
    const v = this.latest;
    if (!v || !v.self.alive) return;
    this.orderStamp++;
    this.cancelQueuedCast(null);
    this.castPred.ownerActed(this.estNow());
    const n = this.sendAction("attack", allowOwn ? { type: "attack", target: target.id, allowOwn: true } : { type: "attack", target: target.id, keep: true });
    this.predictor.issueAttack(n, target.id, this.estNow());
    this.attackPred.setOrder(n);
    this.orderPoint = null;
    this.orderTarget = { id: target.id, at: this.now };
  }

  /** game.ts movementOrdered: a held attack and a queued cast are no longer wanted; a channel ends. */
  private movementOrdered(): void {
    this.orderStamp++;
    this.dropHeldAttack();
    this.cancelQueuedCast(null);
    this.castPred.ownerActed(this.estNow());
  }

  /** game.ts escaped: an own cast that takes the Operative away ends every order given before it. */
  private escaped(n: number): void {
    this.dropHeldAttack();
    this.attackPred.setOrder(n);
    this.predictor.endOrder();
    this.orders.ordered(n, this.estNow());
  }

  /** game.ts orderStop. */
  private orderStop(): void {
    this.movementOrdered();
    const n = this.send({ type: "stop" });
    this.predictor.issueStop(n, this.estNow());
    this.attackPred.setOrder(n);
  }

  /** game.ts pickableOf, pickableOfStructure: the unit or structure an intent names, as it may be ordered at. */
  private pickable(id: number): Pickable | null {
    const v = this.latest;
    if (!v) return null;
    const e = this.statesNow.get(id)?.e ?? v.entities.find((x) => x.id === id);
    if (e) {
      if (e.kind === "projectile" || e.kind === "pickup" || e.inert || this.hidden.has(e.id)) return null;
      const pos = this.lastPos.get(e.id);
      return {
        id: e.id,
        x: pos?.x ?? e.x,
        y: pos?.y ?? e.y,
        // A Sensor is small and hovers: it is clicked on its disc, a little more generously than its body.
        radius: e.kind === "sensor" ? Math.max(e.radius, 0.55) : e.radius,
        team: e.team,
        kind: e.kind,
        attackable: !e.inert && (e.team !== v.team || e.kind === "drone"),
      };
    }
    const s = v.structures.find((x) => x.id === id);
    if (s) return this.pickableOfStructure(s);
    return null;
  }

  private pickableOfStructure(s: StructureView): Pickable {
    return { id: s.id, x: s.x, y: s.y, radius: s.radius, team: s.team, kind: "structure", attackable: s.status === "up" && s.vulnerable };
  }

  /** game.ts orderAttackMove: the core walks to the point and takes the targets; the client only sends the command. */
  private orderAttackMove(x: number, y: number, target: Pickable | null): void {
    const v = this.latest;
    if (!v || !v.self.alive) return;
    const p = this.nav.reachable(this.predictor.x, this.predictor.y, x, y, this.predictor.radius) ?? { x, y };
    const cmd: Command = target ? { type: "attackMove", x: p.x, y: p.y, target: target.id } : { type: "attackMove", x: p.x, y: p.y };
    this.movementOrdered();
    const n = this.send(cmd);
    this.attackPred.setOrder(n);
    if (target) this.predictor.issueAttack(n, target.id, this.estNow());
    else this.predictor.issueMove(n, p.x, p.y, this.estNow());
    this.orderPoint = { x: p.x, y: p.y, at: this.now, kind: "attackMove" };
    this.orderTarget = target ? { id: target.id, at: this.now } : null;
  }

  // -------------------------------------------------------------------------------------------------------------
  // Casting (quick cast at the pointer)

  private programInSlot(slot: number): ProgramInfo | null {
    const v = this.latest;
    const id = this.slots[slot];
    if (!v || !id) return null;
    return this.ownProgram(v, id);
  }

  ownProgram(view: PlayerView, id: string): ProgramInfo | null {
    const borrowed = view.self.programs.find((state) => state.id === id)?.borrowed;
    return borrowed ? this.book.info(borrowed) : this.book.held(view.self.build.programs, id);
  }

  /** Charges the bar and the checks count with: the server's, minus casts it has not answered yet. */
  chargesOf(id: string): number {
    const v = this.latest;
    const st = v?.self.programs.find((p) => p.id === id);
    if (!st) return 0;
    const s = this.spent.get(id);
    return Math.max(0, st.charges - (s && s.until > this.now ? s.charges : 0));
  }

  /** Busy while the own wind-up or channel runs, in the prediction and on the server. */
  private busyNow(s: PlayerView["self"]): boolean {
    return (s.casting !== null && s.casting.kind === "windup") || this.estNow() < Math.max(this.castPred.busyUntil(), this.castPred.serverBusyUntil());
  }

  /** game.ts aimInput. */
  aimInput(info: ProgramInfo): Parameters<typeof aimCast>[0] | null {
    const v = this.latest;
    const g = this.pointer && this.pointer.onMap ? this.pointer : null;
    if (!v || !g) return null;
    const s = v.self;
    const h = this.hovered;
    return {
      info,
      sx: this.predictor.visualX,
      sy: this.predictor.visualY,
      selfId: s.id,
      selfRadius: s.radius,
      myTeam: v.team,
      cx: g.x,
      cy: g.y,
      hovered: h ? { id: h.id, x: h.x, y: h.y, radius: h.radius, team: h.team, kind: h.kind } : null,
      charges: this.chargesOf(info.id),
      bandwidth: s.bandwidth,
      energy: s.energy,
      integrity: s.integrity,
      credits: s.credits,
      disabled: s.disabled,
      rooted: s.rooted,
      busy: this.busyNow(s),
      stage: this.stageNow(info.id, info).stage,
    };
  }

  /** game.ts beginAim: a Program key went down. */
  private beginAim(slot: number, keyLabel: string, shopLabel: string): void {
    const v = this.latest;
    if (!v) return;
    const info = this.programInSlot(slot);
    if (!info) {
      this.toast(emptySlotMessage(keyLabel, v.self.canShop, shopLabel));
      return;
    }
    if (!v.self.alive) {
      this.toast("Offline");
      return;
    }
    if (info.kind === "passive") {
      this.toast(`${info.name} is passive: always on`);
      return;
    }
    this.aMode = false;
    this.aiming = { slot, info };
    if (this.chargesOf(info.id) === 0) this.showChargeWait(info.id);
  }

  private cancelAim(): void {
    this.aiming = null;
  }

  /** game.ts releaseAim: the key came up or the left button confirmed. */
  private releaseAim(): void {
    const a = this.aiming;
    if (!a) return;
    this.refreshHover();
    this.cancelAim();
    this.castNow(a.slot, a.info);
  }

  /** game.ts castNow. */
  private castNow(slot: number, info: ProgramInfo): void {
    const input = this.aimInput(info);
    if (!input) return;
    this.orderStamp++;
    const r = aimCast(input);
    if (!r.cmd) {
      // A targeted Program out of reach: walk into range and cast there (queued cast), instead of refusing.
      if (r.reason === "outOfRange" && r.target) {
        this.queueCast(slot, info, r.target);
        return;
      }
      if (r.reason !== "noCharge" || !this.showChargeWait(info.id)) this.toast(CAST_REASON_TEXT[r.reason ?? ""] ?? "Cannot cast now");
      return;
    }
    this.cancelQueuedCast(null);
    this.sendCast(slot, info, r, input.stage ?? 0);
  }

  /** game.ts sendCast: sends a cast the aim allows and predicts it. */
  private sendCast(slot: number, info: ProgramInfo, r: AimResult, stage: number): number {
    const cmd = r.cmd;
    if (!cmd) return -1;
    const est = this.estNow();
    const n = this.sendAction("cast", cmd);
    const now = this.now;
    this.sentCasts.push({ n, slot, program: info.id, at: now, seq: null, seen: false });
    if (this.sentCasts.length > 30) this.sentCasts.shift();
    if (info.maxCharges > 0 && stage === 0) {
      const s = this.spent.get(info.id);
      // Shown as spent until the server's charges have caught up (two windows and a margin).
      this.spent.set(info.id, { charges: (s && s.until > now ? s.charges : 0) + 1, until: now + ((this.match.windowTicks * 2 + 8) * 1000) / this.match.tickRate });
    }
    // The prediction: the wind-up starts now at the drawn Operative, and what the core will create follows.
    const target = r.target && cmd.target !== undefined ? { id: r.target.id, x: r.target.x, y: r.target.y, radius: r.target.radius } : null;
    const st = info.stages[stage] ?? info.stages[0];
    if (st.shape.kind === "move") this.escaped(n);
    // A cast shows the figure from its wind-up on; the Uplink gives nothing away (spec v3 section 7, concealment).
    if (!info.recall) this.conceal.acted(est, this.revealTicks, this.ticks(info.castSeconds));
    const ax = target ? target.x : (cmd.x ?? this.predictor.visualX + this.predictor.facingX);
    const ay = target ? target.y : (cmd.y ?? this.predictor.visualY + this.predictor.facingY);
    this.castPred.begin(n, info, stage, { sx: this.predictor.x, sy: this.predictor.y, ax: cmd.x ?? this.predictor.x, ay: cmd.y ?? this.predictor.y, target, team: this.match.team }, est);
    this.beats.push({ kind: "castStart", at: est, n, slot, info, stage, target: target?.id ?? null, fromX: this.predictor.visualX, fromY: this.predictor.visualY, toX: ax, toY: ay, releaseAt: est + this.ticks(info.castSeconds) });
    this.noteStageCast(info, stage, est);
    this.castAt.set(slot, now);
    if (cmd.x !== undefined && cmd.y !== undefined) this.predictor.face(target ? target.x : cmd.x, target ? target.y : cmd.y);
    return n;
  }

  /** game.ts uplink: the Uplink key casts at once, like a release. */
  private uplink(): void {
    const v = this.latest;
    if (!v || this.ended) return;
    const c = uplinkChoice(this.book, v);
    if (c.info === null) {
      this.toast(c.text);
      return;
    }
    if (!v.self.alive) {
      this.toast("Offline");
      return;
    }
    if (this.aiming) this.cancelAim();
    this.castNow(c.innate ? UPLINK_SLOT : this.slotOf(c.info.id), c.info);
  }

  /** game.ts slotLock: why a slot cannot be cast right now. */
  slotLock(id: string, info: ProgramInfo, v: PlayerView, stage: number): string | null {
    const input = this.aimInput(info) ?? {
      info,
      sx: v.self.x,
      sy: v.self.y,
      selfId: v.self.id,
      selfRadius: v.self.radius,
      myTeam: v.team,
      cx: v.self.x,
      cy: v.self.y,
      hovered: null,
      charges: this.chargesOf(id),
      bandwidth: v.self.bandwidth,
      energy: v.self.energy,
      integrity: v.self.integrity,
      credits: v.self.credits,
      disabled: v.self.disabled,
      rooted: v.self.rooted,
      busy: false,
      stage,
    };
    const r = readiness(input);
    if (r === "noCharge" || r === "noBandwidth" || r === "noEnergy" || r === "noIntegrity" || r === "noCredits" || r === "disabled" || r === "busy") return r;
    if (r === "rooted") return "disabled";
    // Out of range: a targeted Program while a unit under the pointer is beyond its reach (a cast now walks there first).
    const h = this.hovered;
    const st = info.stages[Math.min(stage, info.stages.length - 1)];
    if ((st.aim === "enemy" || st.aim === "ally") && h && (st.aim === "enemy") === (h.team !== v.team)) {
      const reach = st.castRange + h.radius;
      if (Math.hypot(h.x - this.predictor.x, h.y - this.predictor.y) > reach) return "outOfRange";
    }
    return null;
  }

  // -------------------------------------------------------------------------------------------------------------
  // Intents (game.ts pointerDown, attackMoveClick, action)

  /** The pointer on the ground and what is under it. */
  setPointer(x: number, y: number, hovered: number | null, onMap: boolean): void {
    this.pointer = { x, y, hovered, onMap };
    this.refreshHover();
  }

  /** game.ts pick, as far as the client decides it: the drawing side names the unit, the client says whether it counts. */
  private refreshHover(): void {
    const v = this.latest;
    const p = this.pointer;
    this.hovered = null;
    if (!v || !p || !p.onMap || p.hovered === null || !v.self.alive) return;
    const h = this.pickable(p.hovered);
    if (!h) return;
    if (h.kind === "structure") {
      if (h.team !== v.team && v.structures.some((s) => s.id === h.id && s.status === "up")) this.hovered = h;
      return;
    }
    // Own units count only for a deny (attack-move on an own Drone) and while an ally-targeted Program is aimed.
    const allyAim = this.aiming !== null && this.aiming.info.aim === "ally";
    if (h.team === v.team && !(this.aMode && h.kind === "drone") && !allyAim) return;
    this.hovered = h;
  }

  private get open(): boolean {
    return this.live && !this.ended;
  }

  /** Right click on the ground; `held` while the button stays down. */
  moveTo(x: number, y: number, held: boolean, now: number): void {
    this.now = now;
    if (!this.open) return;
    if (this.aiming) {
      // While a Program is aimed the right button cancels, and does nothing else.
      if (!held) this.cancelAim();
      return;
    }
    if (held) {
      const d = this.heldMove;
      if (!d || now - d.at < HELD_MOVE_MS || Math.hypot(x - d.lastX, y - d.lastY) <= HELD_MOVE_DISTANCE) return;
      this.heldMove = { lastX: x, lastY: y, at: now };
      this.orderMove(x, y, false);
      return;
    }
    if (this.shiftHeld && this.settings.attackMoveClick) {
      this.heldMove = null;
      this.attackMoveClick(x, y, null);
      return;
    }
    this.aMode = false;
    this.orderMove(x, y, true);
    this.heldMove = { lastX: x, lastY: y, at: now };
  }

  /** Right click on a unit or structure; `at`: where the click fell on the ground, if the drawing side says it. */
  attackUnit(target: number, now: number, at: { x: number; y: number } | null = null): void {
    this.now = now;
    if (!this.open) return;
    if (this.aiming) {
      this.cancelAim();
      return;
    }
    const h = this.pickable(target);
    const p = at ?? this.pointer ?? (h ? { x: h.x, y: h.y } : null);
    if (!p) return;
    if (this.shiftHeld && this.settings.attackMoveClick) {
      this.heldMove = null;
      this.attackMoveClick(p.x, p.y, h);
      return;
    }
    this.aMode = false;
    this.heldMove = null;
    if (h && h.team !== this.match.team && h.attackable) {
      this.orderAttack(h, false);
    } else if (h && h.kind === "structure") {
      // A shielded structure cannot be attacked yet: walk up to it and say why.
      this.orderMove(p.x, p.y, true);
      this.toast("Target is invulnerable");
    } else {
      this.orderMove(p.x, p.y, true);
    }
  }

  /** The attack-move confirmed on the ground or on a unit. */
  attackMoveTo(x: number, y: number, target: number | null, now: number): void {
    this.now = now;
    if (!this.open) return;
    this.attackMoveClick(x, y, target === null ? null : this.pickable(target));
  }

  /** game.ts attackMoveClick: onto an enemy it attacks that enemy first, onto an own Drone it denies. */
  private attackMoveClick(x: number, y: number, h: Pickable | null): void {
    this.aMode = false;
    if (h && h.team === this.match.team && h.kind === "drone") {
      // Deny: an explicit attack with allowOwn; the attack-move itself never takes an own Drone.
      this.orderAttack(h, true);
    } else if (h && h.team !== this.match.team && h.attackable) {
      this.orderAttackMove(x, y, h);
    } else {
      this.orderAttackMove(x, y, null);
    }
  }

  stop(now: number): void {
    this.now = now;
    if (!this.open) return;
    this.aMode = false;
    this.heldMove = null;
    this.orderStop();
  }

  attackMoveMode(on: boolean): void {
    if (this.open) this.aMode = on;
  }

  programDown(slot: number, keyLabel: string, shopLabel: string, now: number): void {
    this.now = now;
    if (!this.open) return;
    if (slot === UPLINK_SLOT) this.uplink();
    else this.beginAim(slot, keyLabel, shopLabel);
  }

  programUp(slot: number, now: number): void {
    this.now = now;
    if (this.aiming && this.aiming.slot === slot) this.releaseAim();
  }

  /** Right click or Escape while aiming, Escape with a queued cast or in attack-move mode. Returns whether it did something. */
  cancel(now: number): boolean {
    this.now = now;
    if (this.aiming) this.cancelAim();
    else if (this.castQueue.current) this.cancelQueuedCast(null);
    else if (this.aMode) this.aMode = false;
    else return false;
    return true;
  }

  uplinkKey(now: number): void {
    this.now = now;
    if (this.open) this.uplink();
  }

  minimapMove(x: number, y: number, now: number): void {
    this.now = now;
    if (this.open) this.orderMove(x, y, true);
  }

  // -------------------------------------------------------------------------------------------------------------
  // Recast stages

  ticks(seconds: number): number {
    return seconds <= 0 ? 0 : Math.max(1, Math.round(seconds * this.match.tickRate));
  }

  /** game.ts stageNow: the recast stage a Program is at as the client counts it now. */
  stageNow(id: string, info: ProgramInfo | null): { stage: number; of: number; left: number; total: number } {
    const none = { stage: 0, of: info ? info.stages.length : 1, left: 0, total: 0 };
    if (!info || info.stages.length < 2) return none;
    const est = this.estNow();
    const total = this.ticks(info.recastWindow);
    const pred = this.predictedStage.get(id);
    if (pred && est < pred.validUntil) return pred.stage > 0 ? { stage: pred.stage, of: info.stages.length, left: Math.max(0, pred.windowEnd - est), total } : none;
    const v = this.latest;
    const st = v?.self.programs.find((p) => p.id === id);
    if (!v || !st || st.stage === 0) return none;
    const left = st.stageTicksLeft - (est - v.tick);
    // A cast now reaches the core about one window later: a stage about to close counts as closed.
    if (left <= this.match.windowTicks / 2) return none;
    return { stage: st.stage, of: info.stages.length, left, total };
  }

  /** game.ts noteStageCast. */
  private noteStageCast(info: ProgramInfo, stage: number, est: number): void {
    if (info.stages.length < 2) return;
    const windup = this.ticks(info.castSeconds);
    const next = stage + 1 < info.stages.length ? stage + 1 : 0;
    this.predictedStage.set(info.id, {
      stage: next,
      until: est + windup + this.ticks(info.recastWindow),
      windowEnd: est + windup + this.ticks(info.recastWindow),
      total: this.ticks(info.recastWindow),
      validUntil: est + windup + 2 * this.match.windowTicks + 9,
    });
  }

  // -------------------------------------------------------------------------------------------------------------
  // Queued cast: a targeted Program out of range walks into range first

  /** game.ts queueCast. */
  private queueCast(slot: number, info: ProgramInfo, target: AimUnit): void {
    this.dropHeldAttack();
    this.castPred.ownerActed(this.estNow());
    this.castQueue.queue(slot, info, target.id, this.orderStamp);
    this.updateQueuedCast(this.estNow());
  }

  private cancelQueuedCast(reason: string | null): void {
    if (!this.castQueue.current) return;
    this.castQueue.cancel();
    if (reason) this.toast(reason);
  }

  /** game.ts updateQueuedCast: every frame, walk on towards the unit, cast once in range, or give up. */
  private updateQueuedCast(est: number): void {
    const q = this.castQueue.current;
    const v = this.latest;
    if (!q || !v) return;
    const unit = v.entities.find((x) => x.id === q.target);
    const tower = unit ? undefined : v.structures.find((x) => x.id === q.target && x.status === "up" && x.visible);
    const pos = this.lastPos.get(q.target);
    const seen = (unit !== undefined || tower !== undefined) && !this.hidden.has(q.target) && pos !== undefined;
    const kind = unit ? unit.kind : "structure";
    const team = unit ? unit.team : (tower?.team ?? "N");
    const radius = unit ? unit.radius : (tower?.radius ?? 0.5);
    const s = this.statesNow.get(q.target);
    const stage = this.stageNow(q.info.id, q.info).stage;
    const input = this.aimInput(q.info);
    if (!input) return;
    const probe = (tx: number, ty: number): AimResult => aimCast({ ...input, stage, cx: tx, cy: ty, hovered: { id: q.target, x: tx, y: ty, radius, team, kind } });
    const step = this.castQueue.step({
      est,
      alive: v.self.alive,
      sx: this.predictor.x,
      sy: this.predictor.y,
      target: seen && pos ? { x: pos.x, y: pos.y, radius, dx: s?.dx ?? 0, dy: s?.dy ?? 0, moveSpeed: unit?.moveSpeed ?? 0 } : null,
      died: this.deadUnits.has(q.target),
      castRange: q.info.stages[Math.min(stage, q.info.stages.length - 1)].castRange,
      // The unit is drawn 1.5 windows in the past, and a cast applies about one window from now.
      aheadTicks: this.timeline.delay + this.match.windowTicks,
      tickRate: this.match.tickRate,
      check: (tx, ty) => probe(tx, ty).reason,
    });
    if (step.kind === "cancel") {
      if (step.reason) this.toast(step.reason);
    } else if (step.kind === "move") {
      this.orderMove(step.x, step.y, false, true);
    } else if (step.kind === "cast") {
      const r = probe(step.x, step.y);
      if (!r.cmd) return;
      // Stop where it casts (the walk was the client's), and cast.
      const stop = this.send({ type: "stop" });
      this.predictor.issueStop(stop, est);
      this.sendCast(step.queued.slot, step.queued.info, r, stage);
      const c = this.sentCasts[this.sentCasts.length - 1];
      if (c) c.queued = step.queued;
    }
  }

  // -------------------------------------------------------------------------------------------------------------
  // Frame

  private lookup = (id: number): TargetInfo | null => {
    const v = this.latest;
    if (!v) return null;
    const e = v.entities.find((x) => x.id === id);
    if (e) return { x: e.x, y: e.y, radius: e.radius };
    const s = v.structures.find((x) => x.id === id && x.status === "up" && x.visible);
    return s ? { x: s.x, y: s.y, radius: s.radius } : null;
  };

  /** The Program a seat holds under an id: from its public build, or the innate Uplink every seat holds. */
  infoOf(seat: number, program: string | null): ProgramInfo | null {
    if (program === null || seat < 0) return null;
    return this.book.held(this.latest?.players[seat]?.build.programs, program);
  }

  seatOf(id: number | null): number {
    if (id === null) return -1;
    return this.latest?.entities.find((e) => e.id === id)?.seat ?? -1;
  }

  isOperative(id: number): boolean {
    if (id === this.latest?.self.id) return true;
    const kind = this.statesNow.get(id)?.e.kind ?? this.latest?.entities.find((x) => x.id === id)?.kind;
    return kind === undefined ? this.latest?.players.some((player) => player.entityId === id) === true : kind === "operative";
  }

  private setLastPos(id: number, x: number, y: number, radius: number, team: DrawnBody["team"], kind: string, subtype: string, maxIntegrity: number): void {
    const existing = this.lastPos.get(id);
    if (existing) {
      existing.x = x;
      existing.y = y;
      existing.radius = radius;
      existing.team = team;
      existing.kind = kind;
      existing.subtype = subtype;
      existing.maxIntegrity = maxIntegrity;
    } else {
      this.lastPos.set(id, { x, y, radius, team, kind, subtype, maxIntegrity });
    }
  }

  /** game.ts processEvents: the view events whose time the picture has reached become beats, in order. */
  private processEvents(renderTick: number, selfId: number): void {
    let i = 0;
    while (i < this.queue.length && this.queue[i].tick <= renderTick) {
      const { ev, tick, predicted, predictedCast } = this.queue[i];
      i++;
      // After a pause without frames old events are dropped instead of replayed in one burst; deaths still hide
      // their units.
      if (ev.tick < renderTick - 30) {
        if (ev.type === "death") this.hidden.add(ev.entity);
        continue;
      }
      let shown = 0;
      switch (ev.type) {
        case "castEnded":
          this.castPred.castEnded(ev.program, this.timeline.now(this.now), this.now);
          if (ev.reason !== "rebuilt") this.toast(`${ev.program}: ${ev.reason === "targetGone" ? "target gone" : ev.reason}`);
          break;
        case "damage": {
          if (!this.lastPos.has(ev.target)) continue;
          if (ev.attacker === selfId && ev.program) this.castPred.contact(ev.program, ev.target);
          shown = ev.amount;
          if (ev.target === selfId) {
            const bracket = this.timeline.at(ev.tick - 0.01);
            if (bracket?.b) {
              const { a, b } = bracket;
              const hp = (t: number) => contactIntegrity(a.self.integrity, b.self.integrity, selfId, b.events, t);
              shown = meterLoss(hp(ev.tick - 1), hp(ev.tick), ev.amount);
            }
          }
          break;
        }
        case "death":
          this.hidden.add(ev.entity);
          break;
        case "pickup":
          if (!ev.implemented) this.toast(`${ev.buff} picked up (no effect yet)`);
          else if (ev.entity === selfId && ev.ticks !== undefined) this.toast(`${ev.buff} for ${Math.round(ev.ticks / this.match.tickRate)} s`);
          break;
        default:
          break;
      }
      this.beats.push({ kind: "event", at: tick, ev, predicted: predicted === true || predictedCast === true, shown });
    }
    if (i > 0) this.queue.splice(0, i);
  }

  /**
   * game.ts frame: one drawn frame. `now` is the client's clock in milliseconds, `dtMs` the time since the frame
   * before. Returns null until the first view has arrived.
   */
  step(now: number, dtMs: number): MatchFrame | null {
    this.now = now;
    if (!this.live && now >= this.goAt) this.live = true;
    const view = this.latest;
    if (!view) return null;
    const seconds = dtMs / 1000;
    const est = this.timeline.now(now);
    const renderTick = est - this.timeline.delay;
    this.renderTick = renderTick;
    if (!view.self.alive) this.conceal.reset();
    const ownConcealed = view.self.alive && this.conceal.hidden(view.self.hidden, est);
    // The own wind-up or channel holds the Operative (no walking, no attacks) in the prediction as in the core.
    const busy = this.castPred.busyUntil();
    this.predictor.holdUntil = busy;
    this.attackPred.holdUntil = busy;
    this.predictor.swing = this.attackPred.swing;
    this.flushHeld();
    this.updateQueuedCast(est);
    this.predictor.update(est, dtMs, this.lookup);
    const ip = this.timeline.at(renderTick);
    const sample = ip ? (ip.f > 0.5 && ip.b ? ip.b : ip.a) : view;
    const observed: PlayerView[] = [];
    this.contactViews.advance(renderTick, now, (v) => observed.push(v));
    const presented = this.contactViews.current ?? sample;
    const timelineHp = ip?.b ? contactIntegrity(ip.a.self.integrity, ip.b.self.integrity, view.self.id, ip.b.events, renderTick) : (ip?.a.self.integrity ?? presented.self.integrity);
    const shown = sample.structures === presented.structures ? sample : { ...sample, structures: presented.structures };
    const states = ip ? interpolate(ip) : [];
    this.statesNow.clear();
    for (const s of states) {
      this.setLastPos(s.e.id, s.x, s.y, s.e.radius, s.e.team, s.e.kind, s.e.subtype, s.e.maxIntegrity);
      this.statesNow.set(s.e.id, s);
    }
    for (const s of view.structures) this.setLastPos(s.id, s.x, s.y, s.radius, s.team, "structure", s.kind, s.maxIntegrity);
    const selfPosition = this.lastPos.get(view.self.id);
    if (selfPosition && view.self.alive) {
      selfPosition.x = this.predictor.visualX;
      selfPosition.y = this.predictor.visualY;
    }
    waitForDashContact(this.queue, renderTick, this.lastPos);
    const ownHp = Math.min(view.self.maxIntegrity, timelineHp + pendingDamage(this.queue, view.self.id, renderTick));
    this.processEvents(renderTick, view.self.id);
    // The own Operative is drawn where the prediction says, everything else at render time.
    const others: MatchFrame["others"] = [];
    const present = new Set<number>();
    for (const s of states) {
      present.add(s.e.id);
      if (this.hidden.has(s.e.id)) continue;
      if (s.e.id === view.self.id) continue;
      if (s.e.kind === "projectile") {
        // An own basic shot that a predicted one stands for is not shown twice.
        if (s.e.subtype === "basic" && s.e.sourceId === view.self.id && this.attackPred.covers(s.e.targetId, s.e.id)) continue;
        const flight = this.shotContacts.sample(s, ip?.b ?? null, renderTick);
        if (flight) others.push({ state: flight, integrity: flight.e.integrity });
        continue;
      }
      const delayed = pendingDamage(this.queue, s.e.id, renderTick);
      others.push({ state: s, integrity: delayed ? Math.min(s.e.maxIntegrity, s.e.integrity + delayed) : s.e.integrity });
    }
    for (const id of this.hidden) if (!present.has(id)) this.hidden.delete(id);
    let self: MatchFrame["self"] = null;
    if (view.self.alive && view.entities.some((e) => e.id === view.self.id)) {
      const sx = this.predictor.visualX;
      const sy = this.predictor.visualY;
      self = { x: sx, y: sy, facingX: this.predictor.facingX, facingY: this.predictor.facingY, integrity: ownHp, concealed: ownConcealed };
      const e = view.entities.find((x) => x.id === view.self.id) as EntityView;
      this.setLastPos(view.self.id, sx, sy, e.radius, view.team, "operative", e.subtype, view.self.maxIntegrity);
    }
    const attackPredState = { x: this.predictor.visualX, y: this.predictor.visualY, mode: this.predictor.mode, target: this.predictor.target, range: this.predictor.range, coreX: this.predictor.x, coreY: this.predictor.y };
    const attackTargetAt = (id: number) => {
      const p = this.lastPos.get(id);
      if (!p || this.hidden.has(id)) return null;
      if (!this.statesNow.has(id) && !view.structures.some((st) => st.id === id && st.visible && st.status === "up")) return null;
      const height = p.radius > 1 ? 2.2 : this.isOperative(id) ? 1.15 : 0.6;
      // Where the core has it (vfxAttackFlight.ts, surelyInRange): its place in the newest view and how far it
      // can have walked in the ticks since.
      const known = view.entities.find((e) => e.id === id);
      if (!known) return { ...p, height };
      return { ...p, height, serverX: known.x, serverY: known.y, drift: (known.moveSpeed / this.match.tickRate) * Math.max(0, est - view.tick) };
    };
    // The server stops at the deciding view; predicting on would release the own attack for ever.
    const fighting = stillFighting(view.self.alive, view.winner);
    const swingBefore = this.attackPred.swing;
    const fired = this.attackPred.update(now, est, attackPredState, attackTargetAt, fighting, renderTick);
    // An attack that starts and is released in the same frame (the target was in range with the attack ready).
    if (fired && swingBefore === null) this.beats.push({ kind: "attackWindup", at: est, target: this.attackPred.shots[this.attackPred.shots.length - 1].target, releaseAt: est });
    if (swingBefore === null && this.attackPred.swing !== null) {
      const readyIn = this.attackPred.nextReadySeconds(est, attackPredState, attackTargetAt, view.self.alive);
      this.beats.push({ kind: "attackWindup", at: est, target: this.attackPred.swing, releaseAt: est + (readyIn ?? 0) * this.match.tickRate });
    }
    if (fired) {
      // The predicted shot leaves now: the core keeps the figure visible from the release (concealment).
      this.conceal.acted(est, this.revealTicks);
      const shot = this.attackPred.shots[this.attackPred.shots.length - 1];
      const t = attackTargetAt(shot.target);
      const melee = t !== null && Math.hypot(t.x - attackPredState.x, t.y - attackPredState.y) - view.self.radius - t.radius <= MELEE_REACH;
      this.beats.push({ kind: "attackRelease", at: est, target: shot.target, shot: OWN_SHOT_ID + shot.firedTick, impactAt: shot.estimateHit, melee });
    }
    // Hover and the held right button.
    this.refreshHover();
    // The own casts in the present: wind-ups, shots, zones and telegraphs ahead of the server (castPredict.ts).
    const drawnUnits: DrawnUnit[] = [];
    for (const o of others) {
      const s = o.state;
      if (s.e.kind === "operative" || s.e.kind === "drone" || s.e.kind === "neutral") drawnUnits.push({ id: s.e.id, x: s.x, y: s.y, radius: s.e.radius, team: s.e.team, kind: s.e.kind });
    }
    for (const s of shown.structures) if (s.status === "up") drawnUnits.push({ id: s.id, x: s.x, y: s.y, radius: s.radius, team: s.team, kind: "structure" });
    const predicted: PredictedShape[] = [];
    this.castPred.draw(
      est,
      now,
      self ? { x: self.x, y: self.y, r: view.self.radius } : null,
      drawnUnits,
      (id) => {
        const p = this.lastPos.get(id);
        return p && !this.hidden.has(id) ? { x: p.x, y: p.y, r: p.radius } : null;
      },
      0,
      (shape, style) => predicted.push({ shape: { ...shape }, style: { ...style } }),
      renderTick,
    );
    let aim: MatchFrame["aim"] = null;
    if (this.aiming) {
      const input = this.aimInput(this.aiming.info);
      if (input) aim = { slot: this.aiming.slot, result: aimCast(input) };
    }
    let queued: MatchFrame["queued"] = null;
    const q = this.castQueue.current;
    if (q && view.self.alive) {
      const st = q.info.stages[Math.min(this.stageNow(q.info.id, q.info).stage, q.info.stages.length - 1)];
      queued = { slot: q.slot, target: q.target, range: st.castRange };
    }
    this.assignSlots(view);
    this.fog.ease(seconds);
    const beats = this.beats;
    this.beats = [];
    const arrived = this.arrived;
    this.arrived = [];
    return { view, shown, presented, observed, arrived, ip, est, renderTick, others, self, hovered: this.hovered, aim, queued, predicted, beats, slots: this.slots };
  }

  /** actionbar.ts assign: when the build changed, its Programs take the slots, each keeping the one it has. */
  private assignSlots(view: PlayerView): void {
    if (this.slotRevision === view.self.revision) return;
    this.slotRevision = view.self.revision;
    const active = view.self.build.programs.flatMap((def) => {
      if (def.id === this.uplinkId) return [];
      const info = this.book.info(def);
      return info && info.kind !== "passive" ? [def.id] : [];
    });
    this.slots = assignSlots(this.slots, active);
  }

  /** What an Operative is doing that is a channel, as figures show it (game.ts figureState). */
  channelOf(view: PlayerView, e: EntityView): "uplink" | "channel" | null {
    return channelLook(this.book, view, e);
  }
}
