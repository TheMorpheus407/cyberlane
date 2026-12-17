// The seam's Frame filled from a stepped match: the reference of native/client/frame/ (frame, entities, self).
// The fields and their names are those of native/client/view/*.h; an enum is written as its enumerator's name, a
// `float` field is rounded to single precision here as the C++ assignment does, times are seconds on the display
// clock (ticks / tick rate). What the browser client decided inside its drawing code (units.ts, bars.ts,
// actionbar.ts, effects.ts) and the seam wants decided by the logic is decided here; each such rule says where its
// numbers come from.
//
// Parts the first cut leaves empty are listed in port/design/port-client.md with the file that fills each
// (frame/hud, frame/shop, frame/editor, frame/screens, frame/audio, frame/bars for the bars' sizes).
import type { EntityView, MatchStart, PlayerView, TeamName, ViewEvent } from "@cyberlane/protocol";
import { drawnSpeed, newSpeedTrack, type SpeedTrack } from "../../../packages/client/src/game/drawnSpeed.ts";
import { UplinkTracker, type ActiveUplinkChannel, type UplinkTransition, type UplinkUnitSample } from "../../../packages/client/src/game/uplinkState.ts";
import { objectiveRules } from "../../../packages/client/src/game/objectives.ts";
import { hitPriority } from "../../../packages/client/src/game/hitFeedbackModel.ts";
import { droneLastHitReward } from "../../../packages/client/src/game/vfxLastHitModel.ts";
import type { ProgramInfo } from "../../../packages/client/src/programs/model.ts";
import type { Match, MatchBeat, MatchFrame } from "./match.ts";
import { OWN_SHOT_ID, UPLINK_SLOT } from "./match.ts";

const f = Math.fround;
const v2 = (x: number, y: number) => ({ x: f(x), y: f(y) });

type Json = Record<string, unknown>;

/** The seam's ids for what the client predicts (frame.h: ">= 1,000,000,000"); casts follow the shots. */
const OWN_CAST_ID = 1_500_000_000;
/** The white band of recent loss (entities.h, Bar::recentLoss; bars.ts): held, then drained by this share of the bar per second. */
const LOSS_HOLD_SECONDS = 0.22;
const LOSS_DRAIN_PER_SECOND = 0.9;
/** Attacks in a row count as a combo while they follow each other within this (entities.h, Action::combo). */
const COMBO_SECONDS = 1.85;
/** A cast holds its body this long past its release: an attack that is not yet released waits (figureAnim.ts prepAttack). */
const CAST_HOLD_SECONDS = 0.14;
/**
 * The own Uplink: how long past its predicted end the channel is held for the view that takes the Operative home, and
 * how long a cut one counts as broken (game.ts syncUplinks, in ticks).
 */
const UPLINK_GRACE_TICKS = 12;
const UPLINK_CUT_TICKS = 6;
/** A unit this close to its attacker's edge is struck, not shot at (game.ts releaseAttack). */
const MELEE_REACH = 1.2;
/** How fast the body's concealment follows the flag (entities.h, Entity::concealed; concealModel.ts approach). */
const CONCEAL_RATE = 8;
/**
 * How long a fallen body stays listed with the action Dead (entities.h, ActionKind::Dead): an Operative until its
 * respawn if that is earlier, every other unit for the time its fall takes.
 */
const DEAD_OPERATIVE_SECONDS = 4;
const DEAD_UNIT_SECONDS = 1.6;
/**
 * How strongly an enemy structure's range ring shows (entities.h, Structure::rangeShown; game.ts frame, "Range
 * circles"): while it targets the own Operative, and while the own Operative is within its range and this margin.
 */
const RANGE_SHOWN_TARGETED = 0.95;
const RANGE_SHOWN_NEAR = 0.3;
const RANGE_NEAR_MARGIN = 4;

const KIND: Record<string, string> = { operative: "Operative", drone: "Drone", neutral: "Neutral", projectile: "Projectile", pickup: "Pickup", sensor: "Sensor" };
const STATUS: Record<string, string> = { slow: "Slow", haste: "Haste", stun: "Stun", root: "Root", airborne: "Airborne", buff: "Buff", debuff: "Debuff", shield: "Shield", dot: "Dot", hot: "Hot", stack: "Stack", reveal: "Reveal", empower: "Empower" };
const ZONE: Record<string, string> = { zone: "Zone", telegraph: "Telegraph", trap: "Trap", barrier: "Barrier", portal: "Portal", wall: "Wall", pickup: "Pickup", smoke: "Smoke", brush: "Brush", time_stop: "TimeStop" };
const SHAPE: Record<string, string> = { self: "Self", target: "Target", line: "Line", cone: "Cone", circle: "Circle", nova: "Nova", move: "Move" };
const SOURCE: Record<string, string> = { basicAttack: "BasicAttack", program: "Program", daemon: "Daemon", dot: "Dot", summon: "Summon", reflect: "Reflect", world: "World", structure: "Structure", drone: "Drone", neutral: "Neutral" };
const cap = (s: string) => (s.length ? s[0].toUpperCase() + s.slice(1) : s);

/** A unit that died: where it was listed last, and from when to when its body lies there. */
interface Fallen {
  startedAt: number;
  endsAt: number;
  body: Json | null;
}

const BLANK_ACTION: Json = { releaseAt: 0, endsAt: 0, target: -1, aim: { x: 0, y: 0 }, reach: 0, program: "", shape: "None", combo: 0, progress: 0, anticipation: 0, predicted: false };

interface Track {
  x: number;
  y: number;
  facingX: number;
  facingY: number;
  speed: SpeedTrack;
  integrity: number;
  loss: number;
  lossHeldUntil: number;
  action: Json;
  serial: number;
  concealed: number;
  /** The last attack's place in its chain and whether it was a strike; the chains of strikes and of shots are counted apart (figureAnim.ts comboCursor). */
  combo: number;
  melee: boolean;
  comboMelee: number;
  comboRanged: number;
  lastMeleeAt: number;
  lastRangedAt: number;
  /** An attack that waits for the cast before it to be through (figureAnim.ts prepAttack), and until when a cast holds. */
  pending: Json | null;
  castUntil: number;
  seen: number;
}

/** An Operative's Uplink in this frame (uplinkState.ts ActiveUplinkChannel) with what the Action needs besides. */
interface UplinkNow {
  startedAt: number;
  remaining: number;
  progress: number;
  anticipation: number;
  program: string;
  predicted: boolean;
  fresh: boolean;
}

export class FrameBuilder {
  private readonly match: MatchStart;
  /** A pickup's whole time on the ground in ticks (objectives.ts pickupOf). */
  private readonly pickupTicks: number;
  /** The tick from which the Relay can be taken (objectives.ts objectiveRules), if the balance gives one. */
  private readonly relayFirstTick: number | undefined;
  private readonly tracks = new Map<number, Track>();
  private readonly fallen = new Map<number, Fallen>();
  /** The entities of the frame before, by id: what a body that falls in this frame looked like. */
  private listed = new Map<number, Json>();
  private frameNo = 0;
  private fogRevision = 0;
  private fogSum = -1;
  /** The Uplinks of all visible Operatives (uplinkState.ts), those of this frame by unit, and when each began. */
  private readonly uplinkTracker = new UplinkTracker();
  /** What the tracker said in the frame built last: the sound of an Uplink follows it (session.ts, audio.syncUplink). */
  uplinkTransitions: readonly UplinkTransition[] = [];

  /** The channels the tracker holds (uplinkState.ts), active or not. */
  get uplinkChannels(): readonly ActiveUplinkChannel[] {
    return this.uplinkTracker.channels;
  }
  private uplinkNow = new Map<number, UplinkNow>();
  private readonly uplinkSince = new Map<number, number>();
  /** The own Uplink cast that has taken the Operative home: it does not start a second channel while its grace runs. */
  private uplinkDeparted: number | null = null;
  /** The server tick at which the own Uplink ended; older snapshots must not revive a cut channel (game.ts ownUplinkCutTick). */
  private uplinkCutTick = -Infinity;

  constructor(match: MatchStart) {
    this.match = match;
    const rules = objectiveRules(match.balance);
    this.pickupTicks = rules.pickupTicks || 900;
    this.relayFirstTick = rules.relayFirstTick;
  }

  private relation(team: TeamName | "N", id: number, selfId: number): string {
    if (id === selfId) return "Self";
    if (team === "N") return "Neutral";
    return team === this.match.team ? "Ally" : "Enemy";
  }

  private teamName(team: TeamName | "N"): string {
    return team === "N" ? "Neutral" : team;
  }

  /** A death was told: the body is kept from the frame before, or from the frames in which the view still lists it. */
  private fall(id: number, when: number, operative: boolean): void {
    this.fallen.set(id, { startedAt: when, endsAt: when + (operative ? DEAD_OPERATIVE_SECONDS : DEAD_UNIT_SECONDS), body: this.listed.get(id) ?? null });
  }

  private track(id: number, x: number, y: number, integrity: number): Track {
    let t = this.tracks.get(id);
    if (!t) {
      t = { x, y, facingX: 0, facingY: 1, speed: newSpeedTrack(), integrity, loss: 0, lossHeldUntil: 0, action: {}, serial: 0, concealed: 0, combo: 0, melee: false, comboMelee: 0, comboRanged: 0, lastMeleeAt: -Infinity, lastRangedAt: -Infinity, pending: null, castUntil: -Infinity, seen: 0 };
      this.tracks.set(id, t);
    }
    t.seen = this.frameNo;
    return t;
  }

  /** One frame of a match. `seconds`: real time since the frame before; `rttMs`: the connection's round trip. */
  build(m: Match, fr: MatchFrame, seconds: number, rttMs: number, connected: boolean): Json {
    this.frameNo++;
    const rate = this.match.tickRate;
    const { view, shown } = fr;
    const selfId = view.self.id;
    const now = fr.renderTick / rate;
    const at = (tick: number | null) => (tick === null ? 0 : tick / rate);
    const focus = m.predictor.target ?? view.self.targetId;

    // ---- Beats first: an attack or a cast turns its unit and starts its action in the same frame.
    const events: Json[] = [];
    const startAction = (id: number, action: Json) => {
      const t = this.tracks.get(id);
      if (!t) return;
      // An attack does not take a cast's place before the cast's release + 0.14 s, unless its own release is reached
      // (figureAnim.ts prepAttack); it waits (action()). The own Operative's times are the prediction's.
      const clock = id === selfId ? fr.est / rate : now;
      if (action.kind === "Attack" && clock < t.castUntil && clock < (action.releaseAt as number)) {
        t.pending = action;
        return;
      }
      t.pending = null;
      t.serial++;
      t.action = { ...action, serial: t.serial };
    };
    const face = (id: number, x: number, y: number) => {
      const t = this.tracks.get(id);
      if (!t) return;
      const dx = x - t.x;
      const dy = y - t.y;
      const d = Math.sqrt(dx * dx + dy * dy);
      if (d > 1e-3) {
        t.facingX = dx / d;
        t.facingY = dy / d;
      }
    };
    const combo = (id: number, when: number, melee: boolean): number => {
      const t = this.tracks.get(id);
      if (!t) return 0;
      if (melee) {
        t.comboMelee = when - t.lastMeleeAt <= COMBO_SECONDS ? t.comboMelee + 1 : 0;
        t.lastMeleeAt = when;
      } else {
        t.comboRanged = when - t.lastRangedAt <= COMBO_SECONDS ? t.comboRanged + 1 : 0;
        t.lastRangedAt = when;
      }
      t.combo = melee ? t.comboMelee : t.comboRanged;
      t.melee = melee;
      return t.combo;
    };
    for (const b of fr.beats) this.beat(m, fr, b, events, { startAction, face, combo, at });
    this.uplinks(m, fr, now, events);

    // ---- Entities.
    const entities: Json[] = [];
    const push = (e: EntityView, x: number, y: number, dx: number, dy: number, integrity: number, own: boolean) => {
      const t = this.track(e.id, x, y, integrity);
      const dist = Math.hypot(x - t.x, y - t.y);
      const speed = drawnSpeed(t.speed, dist, seconds);
      t.x = x;
      t.y = y;
      if (own) {
        t.facingX = fr.self!.facingX;
        t.facingY = fr.self!.facingY;
      } else if (dx !== 0 || dy !== 0) {
        t.facingX = dx;
        t.facingY = dy;
      }
      // The white band: what the bar lost, held and then drained.
      if (integrity < t.integrity) {
        t.loss += t.integrity - integrity;
        t.lossHeldUntil = now + LOSS_HOLD_SECONDS;
      } else if (now >= t.lossHeldUntil) {
        t.loss = Math.max(0, t.loss - LOSS_DRAIN_PER_SECOND * e.maxIntegrity * seconds);
      }
      t.integrity = integrity;
      const hiddenFlag = own ? fr.self!.concealed : e.hidden;
      t.concealed = approach(t.concealed, hiddenFlag ? 1 : 0, seconds, CONCEAL_RATE);
      const relation = this.relation(e.team, e.id, selfId);
      const unit = e.kind === "operative" || e.kind === "drone" || e.kind === "neutral";
      const action = this.action(m, fr, e, t, own, speed, now);
      entities.push({
        id: e.id,
        kind: KIND[e.kind],
        subtype: e.kind === "operative" ? (this.match.roster[e.seat]?.figure ?? e.subtype) : e.subtype,
        team: this.teamName(e.team),
        relation,
        seat: e.seat,
        lane: e.lane ?? "",
        pos: v2(x, y),
        facing: v2(t.facingX, t.facingY),
        travel: own ? (m.predictor.moving ? v2(t.facingX, t.facingY) : v2(0, 0)) : v2(dx, dy),
        speed: f(speed),
        radius: f(e.radius),
        presence: 1,
        action,
        integrity: f(integrity),
        maxIntegrity: f(e.maxIntegrity),
        shield: f(e.shield),
        moveSpeed: f(e.moveSpeed),
        disabled: e.disabled,
        rooted: e.rooted,
        inert: e.inert,
        hidden: hiddenFlag,
        concealed: f(t.concealed),
        decoy: e.kind === "operative" && e.sourceId !== null && e.seat < 0,
        predicted: false,
        statuses: e.effects.map((s) => ({ kind: STATUS[s.kind] ?? (s.hostile ? "Debuff" : "Buff"), rules: s.kind, name: s.name, value: f(s.value), endsAt: s.ticksLeft === null ? 0 : at(shown.tick + s.ticksLeft), hostile: s.hostile })),
        buffs: e.buffs.map((b) => ({ name: b.name, endsAt: at(shown.tick + b.ticksLeft), left: f(buffLeft(m, b.name, b.ticksLeft)) })),
        targetId: e.targetId ?? -1,
        sourceId: e.sourceId ?? -1,
        program: e.program ?? "",
        rangeLeft: f(e.rangeLeft),
        expiresAt: e.kind === "pickup" ? at(shown.tick + e.expiresIn) : 0,
        lasts: e.kind === "pickup" ? this.pickupTicks / rate : 0,
        buffLasts: e.kind === "pickup" ? (e.buffs[0]?.ticksLeft ?? 0) / rate : 0,
        dropped: e.kind === "pickup" && e.subtype === "dropped",
        bar: {
          shown: (unit && !e.inert) || e.kind === "sensor",
          integrity: f(integrity),
          maxIntegrity: f(e.maxIntegrity),
          segments: e.kind === "operative" ? Math.round(e.maxIntegrity / 100) : 0,
          recentLoss: f(t.loss),
          width: 0,
          thickness: 0,
          above: 0,
          lastHitMark: m.lastHitMarker && e.kind === "drone" && relation === "Enemy" && e.maxIntegrity > 0 ? f(Math.min(1, view.self.attackDamage / e.maxIntegrity)) : 0,
          attackCharge: f(e.attackCharge),
          rank: own ? "Own" : e.id === focus ? "Focus" : e.kind === "operative" ? "Operative" : "Other",
          dimmed: false,
          label: e.kind === "operative" ? (this.match.roster[e.seat]?.name ?? "") : "",
        },
        ring: { shown: unit, radius: f(e.radius), hovered: fr.hovered?.id === e.id, targeted: e.id === focus },
      });
    };
    for (const o of fr.others) push(o.state.e, o.state.x, o.state.y, o.state.dx, o.state.dy, o.integrity, false);
    if (fr.self) {
      const e = view.entities.find((x) => x.id === selfId) as EntityView;
      push(e, fr.self.x, fr.self.y, 0, 0, fr.self.integrity, true);
    }
    // The own basic shots in flight, ahead of the server (AttackFlights).
    for (const s of m.attackPred.shots) {
      if (s.withdrawn !== null) continue;
      entities.push(predictedShot(OWN_SHOT_ID + s.firedTick, "basic", this.match.team, s.x, s.y, s.dx, s.dy, s.target, selfId, ""));
    }
    // The own casts ahead of the server: a bolt is a shot in flight; areas are zones (below).
    const zones: Json[] = shown.zones.map((z) => ({
      id: z.id,
      kind: ZONE[z.kind],
      team: this.teamName(z.team),
      relation: this.relation(z.team, -1, selfId),
      pos: v2(z.x, z.y),
      radius: f(z.radius),
      startedAt: 0,
      endsAt: z.ticksLeft === null ? 0 : at(shown.tick + z.ticksLeft),
      predicted: false,
      follows: z.follows,
      stopsMove: cap(z.stopsMove),
      stopsShots: cap(z.stopsShots),
      sourceId: z.sourceId ?? -1,
      program: z.program ?? "",
    }));
    let castNo = 0;
    for (const p of fr.predicted) {
      const s = p.shape as unknown as { kind: string; x?: number; y?: number; dx?: number; dy?: number; radius?: number };
      if (s.kind === "bolt") entities.push(predictedShot(OWN_CAST_ID + castNo++, "program", this.match.team, s.x ?? 0, s.y ?? 0, s.dx ?? 0, s.dy ?? 1, -1, selfId, ""));
      else if (s.kind === "disc" || s.kind === "circle") zones.push({ id: OWN_CAST_ID + castNo++, kind: "Zone", team: this.match.team, relation: "Ally", pos: v2(s.x ?? 0, s.y ?? 0), radius: f(s.radius ?? 0), startedAt: now, endsAt: 0, predicted: true, follows: false, stopsMove: "None", stopsShots: "None", sourceId: selfId, program: "" });
    }
    // The fallen: a unit the view no longer lists lies where it was listed last, with the action Dead, until its
    // body is removed. While the view still lists it, it is shown as the view has it.
    const present = new Map<number, Json>();
    for (const e of entities) present.set(e.id as number, e);
    const gone: number[] = [];
    for (const [id, d] of this.fallen) {
      const live = present.get(id);
      if (live !== undefined) {
        d.body = live;
        continue;
      }
      const body = d.body;
      if (body === null || now >= d.endsAt || (body.kind !== "Operative" && body.kind !== "Drone" && body.kind !== "Neutral")) {
        if (body !== null || now >= d.endsAt) gone.push(id);
        continue;
      }
      const action = body.action as Json;
      const bar = body.bar as Json;
      const ring = body.ring as Json;
      entities.push({
        ...body,
        travel: v2(0, 0),
        speed: 0,
        integrity: 0,
        shield: 0,
        hidden: false,
        statuses: [],
        buffs: [],
        targetId: -1,
        action: { ...BLANK_ACTION, kind: "Dead", startedAt: d.startedAt, endsAt: d.endsAt, serial: (action.serial as number) + 1 },
        bar: { ...bar, shown: false, integrity: 0, recentLoss: 0, attackCharge: 0 },
        ring: { ...ring, shown: false, hovered: false, targeted: false },
      });
    }
    for (const id of gone) this.fallen.delete(id);
    this.listed = present;
    entities.sort((a, b) => (a.id as number) - (b.id as number));
    for (const [id, t] of this.tracks) if (t.seen < this.frameNo - 1) this.tracks.delete(id);

    // ---- Structures, objectives, players.
    const structures = shown.structures.map((s) => {
      const target = s.targetId !== null ? m.lastPos.get(s.targetId) : undefined;
      const d = target ? Math.hypot(target.x - s.x, target.y - s.y) : 0;
      const relation = s.team === this.match.team ? "Ally" : "Enemy";
      // The range ring (game.ts frame, "Range circles"): a tower that targets you; enemy towers you approach.
      let rangeShown = 0;
      if (s.team !== this.match.team && s.status === "up") {
        const targetingMe = s.targetId !== null && s.targetId === selfId;
        const away = Math.hypot(s.x - m.predictor.x, s.y - m.predictor.y);
        const reach = s.attackRange + m.predictor.radius;
        if (targetingMe) rangeShown = RANGE_SHOWN_TARGETED;
        else if (view.self.alive && away < reach + RANGE_NEAR_MARGIN) rangeShown = RANGE_SHOWN_NEAR;
      }
      return {
        id: s.id,
        mapId: s.mapId,
        team: s.team,
        relation,
        kind: s.kind,
        lane: s.lane ?? "",
        pos: v2(s.x, s.y),
        radius: f(s.radius),
        attackRange: f(s.attackRange),
        status: cap(s.status),
        vulnerable: s.vulnerable,
        backOnlineAt: at(s.backOnlineTick),
        visible: s.visible,
        integrity: f(s.integrity ?? 0),
        maxIntegrity: f(s.maxIntegrity),
        targetId: s.targetId ?? -1,
        aim: target && d > 1e-3 ? v2((target.x - s.x) / d, (target.y - s.y) / d) : v2(0, 1),
        rangeShown: f(rangeShown),
        bar: { shown: s.status === "up" && s.visible, integrity: f(s.integrity ?? 0), maxIntegrity: f(s.maxIntegrity), segments: 0, dimmed: !s.visible, rank: "Other" },
      };
    });
    const objectives = (shown.objectives ?? []).map((o) => ({
      id: o.id,
      type: cap(o.type),
      pos: v2(o.x, o.y),
      radius: f(o.radius),
      entityId: o.entityId,
      visible: o.visible,
      up: o.up,
      // The Relay before its start: when it opens (objectives.ts worldStateFromView, opensAt); 0 otherwise.
      opensAt: o.type === "relay" && !o.up && this.relayFirstTick !== undefined && shown.tick < this.relayFirstTick ? at(this.relayFirstTick) : 0,
      owned: o.owner !== null,
      owner: o.owner ?? "Neutral",
      ownerRelation: o.owner === null ? "Neutral" : o.owner === this.match.team ? "Ally" : "Enemy",
      lockedUntil: at(o.lockedUntilTick),
      captureRadius: f(o.captureRadius),
      capturing: o.capturingTeam !== null,
      capturingRelation: o.capturingTeam === null ? "Neutral" : o.capturingTeam === this.match.team ? "Ally" : "Enemy",
      captureProgress: f(o.captureProgress ?? 0),
      respawnAt: at(o.respawnTick),
      lane: o.lane ?? "",
    }));
    const players = this.match.roster.map((r) => ({
      seat: r.seat,
      team: r.team,
      relation: r.seat === this.match.seat ? "Self" : r.team === this.match.team ? "Ally" : "Enemy",
      name: r.name,
      figure: r.figure,
      bot: r.bot !== null,
      entity: view.players[r.seat]?.entityId ?? -1,
    }));

    // ---- Fog: the values are compared by their sum and count (a frame is not the place for 20,000 numbers).
    let fogSum = 0;
    for (let i = 0; i < m.fog.value.length; i++) fogSum += m.fog.value[i];
    if (fogSum !== this.fogSum) {
      this.fogSum = fogSum;
      this.fogRevision++;
    }

    return {
      screen: "Match",
      now,
      delta: seconds,
      tick: Math.floor(fr.renderTick),
      serverTick: Math.floor(fr.est),
      ping: f(rttMs),
      connected,
      map: { id: this.match.mapId, mode: this.match.modeId, width: f(this.match.map.width), height: f(this.match.map.height), viewerIsB: this.match.team === "B" },
      players,
      self: this.self(m, fr, now, at),
      entities,
      structures,
      zones,
      objectives,
      fog: { cols: m.fog.cols, rows: m.fog.rows, cell: 1, sum: f(fogSum), revision: this.fogRevision },
      events,
    };
  }

  /**
   * The Uplinks of this frame (game.ts syncUplinks, uplinkState.ts): every visible Operative that channels a Program
   * that takes its owner home is sampled, the own one from the prediction and the others from the view at render
   * time, and the tracker says which channels run and what began, broke, left and arrived.
   */
  private uplinks(m: Match, fr: MatchFrame, now: number, events: Json[]): void {
    const rate = this.match.tickRate;
    const view = fr.view;
    const selfId = view.self.id;
    const samples: UplinkUnitSample[] = [];
    const programs = new Map<number, { program: string; predicted: boolean }>();
    // 1. The own Operative: the predicted cast, or the server's channel where nothing was predicted (a reconnect).
    let channeling = false;
    let broken = false;
    let total = 0;
    let remaining = 0;
    let departing: number | null = null;
    for (const b of fr.beats) {
      if (b.kind !== "event") continue;
      if (b.ev.type === "death") this.uplinkTracker.noteDeath(b.ev.entity);
      else if (b.ev.type === "castEnded" && m.ownProgram(view, b.ev.program)?.recall) {
        broken = true;
        this.uplinkCutTick = Math.max(this.uplinkCutTick, b.ev.tick);
      }
    }
    const selfCasting = view.tick < this.uplinkCutTick ? null : view.self.casting;
    const selfServerInfo = selfCasting !== null && selfCasting.kind === "channel" ? m.ownProgram(view, selfCasting.program) : null;
    const selfServerRecall = selfServerInfo?.recall === true;
    for (const c of m.castPred.casts) {
      if (!c.info.recall || c.channel <= 0 || c.state === "takenBack" || c.n === this.uplinkDeparted) continue;
      const from = c.t0 + c.windup;
      const end = from + c.channel;
      if (c.cutAt !== null) {
        if (fr.est >= from && fr.est < c.cutAt + UPLINK_CUT_TICKS) broken = true;
        continue;
      }
      if (fr.est >= from && fr.est < end + UPLINK_GRACE_TICKS) {
        channeling = true;
        total = c.channel / rate;
        if (selfServerRecall && selfCasting && selfCasting.program === c.program) {
          const drift = Math.max(0, fr.est - view.tick);
          remaining = Math.max(0, (selfCasting.ticksLeft - drift) / rate);
        } else {
          remaining = Math.max(0, (end - fr.est) / rate);
        }
        departing = c.n;
        programs.set(selfId, { program: c.program, predicted: c.state === "pending" });
        break;
      }
    }
    if (broken) channeling = false;
    if (!channeling && !broken && selfServerRecall && selfCasting && selfServerInfo) {
      channeling = true;
      total = m.ticks(channelSeconds(selfServerInfo)) / rate;
      remaining = Math.max(0, (selfCasting.ticksLeft - Math.max(0, fr.est - view.tick)) / rate);
      programs.set(selfId, { program: selfCasting.program, predicted: false });
    }
    // The Operative already stands in its base: the channel closes, and the tracker tells the departure and the arrival.
    const own = this.uplinkTracker.channels.find((ch) => ch.active && ch.unitId === selfId);
    if (channeling && own && Math.hypot(m.predictor.visualX - own.x, m.predictor.visualY - own.y) > 8) {
      channeling = false;
      this.uplinkDeparted = departing;
    }
    samples.push({ id: selfId, figureId: null, teamColor: 0, enemy: false, own: true, alive: view.self.alive, x: m.predictor.visualX, y: m.predictor.visualY, channeling, broken, totalSeconds: total, remainingSeconds: remaining });
    // 2. Everybody else that is seen, at render time.
    for (const o of fr.others) {
      const e = o.state.e;
      if (e.kind !== "operative") continue;
      const uplink = e.casting !== null && m.channelOf(view, e) === "uplink";
      let all = 0;
      let left = 0;
      if (uplink && e.casting) {
        const info = m.infoOf(e.seat, e.casting.program);
        all = info ? m.ticks(channelSeconds(info)) / rate : 0;
        left = Math.max(0, (fr.shown.tick + e.casting.ticksLeft) / rate - now);
        programs.set(e.id, { program: e.casting.program, predicted: false });
      }
      samples.push({ id: e.id, figureId: null, teamColor: 0, enemy: e.team !== this.match.team, own: false, alive: true, x: o.state.x, y: o.state.y, channeling: uplink, totalSeconds: all, remainingSeconds: left });
    }
    const fresh = new Set<number>();
    this.uplinkTransitions = this.uplinkTracker.update(now, samples);
    for (const tr of this.uplinkTransitions) {
      events.push({ at: now, tick: -1, type: "Uplink", entity: tr.unitId, step: cap(tr.kind), pos: v2(tr.x, tr.y) });
      if (tr.kind === "start") fresh.add(tr.unitId);
      else this.uplinkSince.delete(tr.unitId);
    }
    this.uplinkNow = new Map<number, UplinkNow>();
    for (const ch of this.uplinkTracker.channels) {
      if (!ch.active) continue;
      if (fresh.has(ch.unitId)) this.uplinkSince.set(ch.unitId, now - (ch.totalSeconds - ch.remainingSeconds));
      const p = programs.get(ch.unitId);
      this.uplinkNow.set(ch.unitId, {
        startedAt: this.uplinkSince.get(ch.unitId) ?? ch.startedAt,
        remaining: ch.remainingSeconds,
        progress: ch.progress,
        anticipation: ch.anticipation,
        program: p?.program ?? "",
        predicted: p?.predicted ?? false,
        fresh: fresh.has(ch.unitId),
      });
    }
  }

  /**
   * What a body is doing (entities.h, Action). The own Operative's comes from the prediction (the cast it began,
   * the attack that has started), everybody else's from the view at render time: `casting` is a wind-up or a
   * channel with its end, a stun or a knock-up holds the body, a body that moved is moving. An attack is started by
   * its beat (beat()) and lasts until the hit or the projectile's launch; it then falls back to this.
   */
  private action(m: Match, fr: MatchFrame, e: EntityView, t: Track, own: boolean, speed: number, now: number): Json {
    const rate = this.match.tickRate;
    if (t.pending !== null) {
      const clock = own ? fr.est / rate : now;
      if (clock >= t.castUntil || clock >= (t.pending.releaseAt as number)) {
        t.serial++;
        t.action = { ...t.pending, serial: t.serial };
        t.pending = null;
      }
    }
    const keep = t.action as { kind?: string; endsAt?: number };
    let kind = "Idle";
    let fields: Json = {};
    // An Uplink's channel is the tracker's (uplinks()), for the own Operative and for everybody else.
    const up = this.uplinkNow.get(e.id);
    const cast = own
      ? m.castPred.casts.find((c) => c.state !== "takenBack" && fr.est < (c.cutAt ?? c.t0 + c.windup + c.channel) && fr.est >= c.t0 && !(c.info.recall && c.channel > 0 && fr.est >= c.t0 + c.windup))
      : undefined;
    if (up) {
      kind = "Uplink";
      fields = { startedAt: up.startedAt, endsAt: now + up.remaining, program: up.program, progress: f(up.progress), anticipation: f(up.anticipation), predicted: up.predicted };
    } else if (cast) {
      const from = cast.t0 + cast.windup;
      const st = cast.info.stages[Math.min(cast.stage, cast.info.stages.length - 1)];
      if (fr.est < from) {
        kind = "Cast";
        fields = { startedAt: cast.t0 / rate, releaseAt: from / rate, endsAt: from / rate, program: cast.program, shape: SHAPE[st.shape.kind] ?? "None", target: cast.aim.target?.id ?? -1, aim: v2(cast.aim.ax, cast.aim.ay), predicted: cast.state === "pending" };
      } else {
        const end = cast.cutAt ?? from + cast.channel;
        const progress = cast.channel > 0 ? Math.min(1, (fr.est - from) / cast.channel) : 1;
        kind = "Channel";
        fields = { startedAt: from / rate, endsAt: end / rate, program: cast.program, progress: f(progress), anticipation: 0, predicted: cast.state === "pending" };
      }
    } else if (e.casting && !(e.casting.kind === "channel" && m.channelOf(fr.view, e) === "uplink")) {
      const info = m.infoOf(e.seat, e.casting.program);
      const ends = (fr.shown.tick + e.casting.ticksLeft) / rate;
      if (e.casting.kind === "windup") {
        kind = "Cast";
        fields = { releaseAt: ends, endsAt: ends, program: e.casting.program, shape: SHAPE[info?.shape.kind ?? ""] ?? "None", aim: v2(e.casting.x ?? e.x, e.casting.y ?? e.y) };
      } else {
        const total = info ? m.ticks(channelSeconds(info)) / rate : 0;
        const left = Math.max(0, ends - now);
        kind = "Channel";
        fields = { endsAt: ends, program: e.casting.program, progress: f(total > 0 ? Math.min(1, Math.max(0, 1 - left / total)) : 0), anticipation: 0 };
      }
    } else if (e.effects.some((s) => s.kind === "stun" || s.kind === "airborne")) kind = "Stunned";
    else if (e.disabled) kind = "Displaced";
    else if (keep.kind === "Attack" && (keep.endsAt ?? 0) > now) return t.action;
    else if (fr.view.winner !== null && fr.view.winner === e.team) kind = "Victory";
    else if (own ? m.predictor.moving : speed > 0.05) kind = "Move";
    if (kind === "Cast") t.castUntil = (fields.releaseAt as number) + CAST_HOLD_SECONDS;
    if (keep.kind !== kind || (fields.program !== undefined && fields.program !== (t.action as Json).program) || (up !== undefined && up.fresh)) {
      t.serial++;
      t.action = { kind, serial: t.serial, startedAt: now, releaseAt: 0, endsAt: 0, target: -1, aim: v2(0, 0), reach: 0, program: "", shape: "None", combo: 0, progress: 0, anticipation: 0, predicted: false, ...fields };
    } else {
      t.action = { ...t.action, ...fields, startedAt: (fields.startedAt as number | undefined) ?? (t.action as Json).startedAt };
    }
    return t.action;
  }

  private self(m: Match, fr: MatchFrame, now: number, at: (tick: number | null) => number): Json {
    const s = fr.view.self;
    const rate = this.match.tickRate;
    const route: { x: number; y: number }[] = [];
    const r = m.predictor.route;
    for (let i = 0; i + 1 < r.length; i += 2) route.push(v2(r[i], r[i + 1]));
    const order = !s.alive ? "None" : m.predictor.mode === "attack" ? "Attack" : m.predictor.mode === "move" ? (s.attackMove ? "AttackMove" : "Move") : "None";
    let aim: Json = { shown: false, slot: -1, shape: "None", from: v2(0, 0), to: v2(0, 0), range: 0, width: 0, angle: 0, radius: 0, valid: false, snapTarget: -1 };
    if (fr.aim && fr.self) {
      const info = fr.aim.result.cmd ? null : null;
      void info;
      const a = fr.aim;
      const prog = m.ownProgram(fr.view, m.slots[a.slot] ?? m.uplinkId ?? "") ?? null;
      const st = prog ? prog.stages[Math.min(m.stageNow(prog.id, prog).stage, prog.stages.length - 1)] : null;
      const cmd = a.result.cmd;
      const t = a.result.target;
      aim = {
        shown: true,
        slot: a.slot,
        shape: SHAPE[st?.shape.kind ?? ""] ?? "None",
        from: v2(fr.self.x, fr.self.y),
        to: t ? v2(t.x, t.y) : v2(cmd?.x ?? fr.self.x, cmd?.y ?? fr.self.y),
        range: f(st?.castRange ?? 0),
        width: f(shapeNumber(st, "width")),
        angle: f(shapeNumber(st, "angle")),
        radius: f(shapeNumber(st, "radius")),
        valid: a.result.reason === null,
        snapTarget: t?.id ?? -1,
      };
    } else if (m.aMode && fr.self) {
      // The own range while an attack-move is placed (game.ts frame, "Range circles").
      const extra = Math.max(0, m.predictor.radius - 0.5);
      aim = { ...aim, shown: true, shape: "Nova", from: v2(fr.self.x, fr.self.y), to: v2(fr.self.x, fr.self.y), range: f(m.predictor.range + extra + 0.5), valid: true };
    }
    const slot = (index: number, id: string | null, uplink: boolean): Json => {
      const info = id ? m.ownProgram(fr.view, id) : null;
      const state = id ? s.programs.find((p) => p.id === id) : undefined;
      if (!id || !info || !state) return { slot: index, uplink, id: "", name: "", lock: "None", charges: 0, maxCharges: 0 };
      const st = m.stageNow(id, info);
      const stage = info.stages[Math.min(st.stage, info.stages.length - 1)];
      const charges = m.chargesOf(id);
      const lock = m.slotLock(id, info, fr.view, st.stage);
      const castAt = m.castAt.get(index);
      return {
        slot: index,
        uplink,
        id,
        name: info.name,
        lock: lock === null ? "None" : cap(lock),
        stages: info.stages.length,
        shape: SHAPE[stage.shape.kind] ?? "None",
        range: f(stage.castRange),
        width: f(shapeNumber(stage, "width")),
        angle: f(shapeNumber(stage, "angle")),
        radius: f(shapeNumber(stage, "radius")),
        charges,
        maxCharges: state.maxCharges,
        fill: f(charges < state.charges ? 0 : state.fill),
        stage: st.stage,
        stageEndsAt: st.stage > 0 ? (fr.est + st.left) / rate : 0,
        on: state.on,
        bandwidthCost: f(info.cost.bandwidth),
        energyCost: f(info.cost.energy),
        integrityCost: f(info.cost.integrity),
        creditsCost: f(info.cost.credits),
        ready: lock === null,
        blocked: lock ?? "",
        queued: fr.queued?.slot === index,
        borrowed: !!state.borrowed,
        castAt: castAt === undefined ? 0 : castAt / 1000,
      };
    };
    const programs = fr.slots.map((id, i) => slot(i, id, false));
    if (m.uplinkId !== null) programs.push(slot(UPLINK_SLOT, m.uplinkId, true));
    return {
      entity: s.id,
      seat: s.seat,
      team: s.team,
      alive: s.alive,
      respawnAt: s.alive ? 0 : at(fr.view.tick + s.respawnIn),
      integrity: { value: f(fr.self ? fr.self.integrity : s.integrity), max: f(s.maxIntegrity), ratePerSecond: f(s.regen) },
      bandwidth: { value: f(s.bandwidth), max: f(s.maxBandwidth), ratePerSecond: f(s.bandwidthRegen) },
      energy: { value: f(s.energy), max: f(s.maxEnergy), ratePerSecond: f(s.energyRegen) },
      shield: f(s.shield),
      compute: f(s.compute),
      credits: f(s.credits),
      buildPrice: f(s.buildPrice),
      revision: s.revision,
      attackDamage: f(s.attackDamage),
      attackRange: f(s.attackRange),
      attackInterval: f(s.attackCooldown / rate),
      attackReadyAt: at(fr.view.tick + s.attackReadyIn),
      moveSpeed: f(s.moveSpeed),
      visionRange: f(s.visionRange),
      plating: f(s.plating),
      firewall: f(s.firewall),
      projectileSpeed: f(s.projectileSpeed),
      resilience: f(s.resilience),
      critChance: f(s.critChance),
      lifesteal: f(s.lifesteal),
      kineticPen: f(s.kineticPen),
      techPen: f(s.techPen),
      healPower: f(s.healPower),
      rechargeHaste: f(s.rechargeHaste),
      inBase: s.inBase,
      inCover: s.inCover,
      hidden: fr.self ? fr.self.concealed : s.hidden,
      canShop: s.canShop,
      order,
      targetId: m.predictor.target ?? -1,
      route,
      hasOrderPoint: m.orderPoint !== null && m.orderPoint.kind !== "refused",
      orderPoint: m.orderPoint ? v2(m.orderPoint.x, m.orderPoint.y) : v2(0, 0),
      orderAt: m.orderPoint ? m.orderPoint.at / 1000 : m.orderTarget ? m.orderTarget.at / 1000 : 0,
      orderMark: m.orderPoint ? cap(m.orderPoint.kind) : "None",
      orderTarget: m.orderTarget ? m.orderTarget.id : -1,
      aim,
      programs,
    };
  }

  /** One beat in the seam's shape (events.h). */
  private beat(
    m: Match,
    fr: MatchFrame,
    b: MatchBeat,
    out: Json[],
    h: { startAction(id: number, a: Json): void; face(id: number, x: number, y: number): void; combo(id: number, when: number, melee: boolean): number; at(tick: number | null): number },
  ): void {
    const rate = this.match.tickRate;
    const selfId = fr.view.self.id;
    const when = b.at / rate;
    const add = (type: string, tick: number, body: Json) => out.push({ at: when, tick, type, ...body });
    const pos = (id: number | null) => {
      const p = id === null ? undefined : m.lastPos.get(id);
      return p ? v2(p.x, p.y) : v2(0, 0);
    };
    const blank = BLANK_ACTION;
    switch (b.kind) {
      case "toast":
        add("Toast", -1, { text: b.text });
        return;
      case "relocation":
        add("Relocation", -1, { from: v2(b.fromX, b.fromY), to: v2(b.toX, b.toY) });
        return;
      case "ownDown":
        this.fall(selfId, when, true);
        add("Death", -1, { entity: selfId, kind: "Operative", subtype: this.match.roster[this.match.seat]?.figure ?? "", relation: "Self", pos: v2(b.x, b.y) });
        return;
      case "ownRespawn":
        this.fallen.delete(selfId);
        add("Respawn", -1, { entity: selfId, pos: v2(b.x, b.y) });
        return;
      case "retracted":
        add("PredictionRetracted", -1, { entity: selfId, n: b.n });
        return;
      case "attackWindup": {
const sp = m.lastPos.get(selfId);
        const tp = m.lastPos.get(b.target);
        const reach = sp && tp ? Math.hypot(tp.x - sp.x, tp.y - sp.y) - sp.radius - tp.radius : 0;
        const melee = sp !== undefined && tp !== undefined && reach <= MELEE_REACH;
        const c = h.combo(selfId, when, melee);
        if (tp) h.face(selfId, tp.x, tp.y);
        h.startAction(selfId, { ...blank, kind: "Attack", startedAt: when, releaseAt: b.releaseAt / rate, endsAt: b.releaseAt / rate, target: b.target, aim: pos(b.target), reach: f(Math.max(0, reach)), combo: c, predicted: true });
        add("AttackWindup", -1, { attacker: selfId, target: b.target, targetPos: pos(b.target), releaseAt: b.releaseAt / rate, combo: c, melee, predicted: true });
        return;
      }
      case "attackRelease": {
        const t = this.tracks.get(selfId);
        add("AttackRelease", -1, { attacker: selfId, target: b.target, from: pos(selfId), to: pos(b.target), impactAt: b.impactAt / rate, melee: b.melee, combo: t?.combo ?? 0, shot: b.melee ? -1 : b.shot, predicted: true });
        return;
      }
      case "castStart": {
        const st = b.info.stages[Math.min(b.stage, b.info.stages.length - 1)];
        add("CastStart", -1, { caster: selfId, program: b.info.id, shape: SHAPE[st.shape.kind] ?? "None", aim: st.aim === "enemy" ? "Enemy" : st.aim === "ally" ? "Ally" : st.aim === "none" ? "None" : "Point", target: b.target ?? -1, from: v2(b.fromX, b.fromY), to: v2(b.toX, b.toY), releaseAt: b.releaseAt / rate, stage: b.stage + 1, ultimate: m.slotOf(b.info.id) === 3, predicted: true });
        return;
      }
      case "event":
        break;
    }
    const ev = b.ev;
    switch (ev.type) {
      case "damage": {
        const target = m.lastPos.get(ev.target);
        const info = ev.program ? m.infoOf(m.seatOf(ev.attacker), ev.program) : null;
        const operative = m.isOperative(ev.target);
        const critical = ev.critical === true;
        // A basic attack's hit carries the attack it came from: the attacker's last one (game.ts, lastAttackVariant).
        const attack = ev.sourceKind === "basicAttack" && ev.attacker !== null ? this.tracks.get(ev.attacker) : undefined;
        add("Damage", ev.tick, {
          target: ev.target,
          attacker: ev.attacker ?? -1,
          pos: pos(ev.target),
          amount: f(ev.target === selfId ? b.shown : ev.amount),
          absorbed: f(ev.absorbed ?? 0),
          combo: attack?.combo ?? 0,
          melee: attack?.melee ?? false,
          damageType: cap(ev.damageType),
          sourceKind: SOURCE[ev.sourceKind],
          program: ev.program ?? "",
          critical,
          ultimate: info !== null && ev.attacker !== null && m.seatOf(ev.attacker) === this.match.seat && m.slotOf(info.id) === 3,
          shape: SHAPE[info?.shape.kind ?? ""] ?? "None",
          heavy: critical || (target !== undefined && ev.amount >= target.maxIntegrity * 0.15),
          priority: cap(hitPriority(selfId, ev.attacker, ev.target, operative)),
          lethal: fr.view.events.some((e) => e.type === "death" && e.entity === ev.target) || m.hidden.has(ev.target),
        });
        return;
      }
      case "heal":
        add("Heal", ev.tick, { target: ev.target, source: ev.source ?? -1, pos: pos(ev.target), amount: f(ev.amount) });
        return;
      case "attack": {
        if (b.predicted) return; // an own attack the prediction already showed
        const a = m.lastPos.get(ev.attacker);
        const t = ev.target === null ? undefined : m.lastPos.get(ev.target);
const reach = a && t ? Math.hypot(t.x - a.x, t.y - a.y) - a.radius - t.radius : 0;
        const melee = a !== undefined && t !== undefined && reach <= MELEE_REACH;
        const c = h.combo(ev.attacker, when, melee);
        if (t) h.face(ev.attacker, t.x, t.y);
        const shot = ev.target === null ? undefined : fr.others.find((o) => o.state.e.kind === "projectile" && o.state.e.sourceId === ev.attacker && o.state.e.targetId === ev.target);
        h.startAction(ev.attacker, { ...blank, kind: "Attack", startedAt: when, releaseAt: when, endsAt: when + 0.3, target: ev.target ?? -1, aim: pos(ev.target), reach: f(Math.max(0, reach)), combo: c });
        add("AttackRelease", ev.tick, { attacker: ev.attacker, target: ev.target ?? -1, extraTargets: ev.extraTargets ?? [], from: pos(ev.attacker), to: pos(ev.target), impactAt: when, melee, combo: c, shot: shot ? shot.state.e.id : -1, predicted: false });
        return;
      }
      case "attackArc":
        add("AttackArc", ev.tick, { attacker: ev.attacker ?? -1, targets: ev.targets, program: ev.program ?? "" });
        return;
      case "cast": {
        if (b.predicted) return; // an own cast the prediction shows already
        const info = m.infoOf(m.seatOf(ev.caster), ev.program);
        if (ev.caster !== selfId) h.face(ev.caster, ev.x, ev.y);
        add("CastStart", ev.tick, { caster: ev.caster, program: ev.program, shape: SHAPE[info?.shape.kind ?? ""] ?? "None", aim: cap(ev.aim), target: ev.target ?? -1, from: pos(ev.caster), to: v2(ev.x, ev.y), releaseAt: (ev.tick + ev.windup) / rate, stage: 1, ultimate: info !== null && ev.caster === selfId && m.slotOf(info.id) === 3, predicted: false });
        return;
      }
      case "castEnded":
        add("CastEnded", ev.tick, { program: ev.program, reason: ev.reason });
        return;
      case "death": {
        const p = m.lastPos.get(ev.entity);
        if (ev.entity === selfId) return; // told when the view said so (ownDown)
        this.fall(ev.entity, when, p?.kind === "operative");
        add("Death", ev.tick, { entity: ev.entity, kind: p ? (KIND[p.kind] ?? "Drone") : "Drone", subtype: p?.subtype ?? "", relation: p ? this.relation(p.team, ev.entity, selfId) : "Neutral", pos: pos(ev.entity) });
        return;
      }
      case "respawn":
        if (ev.entity === selfId) return; // told when the view brought it back (ownRespawn)
        this.fallen.delete(ev.entity);
        add("Respawn", ev.tick, { entity: ev.entity, pos: pos(ev.entity) });
        return;
      case "kill":
        add("Kill", ev.tick, { victim: ev.victimSeat, killer: ev.killerSeat, assists: ev.assistSeats });
        return;
      case "structure": {
        const s = fr.view.structures.find((x) => x.id === ev.structure);
        add("StructureChanged", ev.tick, { structure: ev.structure, kind: s?.kind ?? "", relation: s ? (s.team === this.match.team ? "Ally" : "Enemy") : "Neutral", pos: s ? v2(s.x, s.y) : v2(0, 0), change: cap(ev.change) });
        return;
      }
      case "wave":
        add("WaveLeft", ev.tick, { wave: ev.wave });
        return;
      case "pickup":
        add("PickupTaken", ev.tick, { entity: ev.entity, buff: ev.buff, pos: pos(ev.entity), lasts: (ev.ticks ?? 0) / rate });
        return;
      case "objective": {
        const o = fr.view.objectives?.find((x) => x.type === ev.objective);
        add("ObjectiveChanged", ev.tick, { objective: cap(ev.objective), change: cap(ev.change), hasTeam: ev.team !== null, relation: ev.team === null ? "Neutral" : ev.team === this.match.team ? "Ally" : "Enemy", pos: o ? v2(o.x, o.y) : v2(0, 0), lane: ev.lane ?? "" });
        return;
      }
      case "credits":
        add("Credits", ev.tick, { amount: f(ev.amount), reason: ev.reason });
        return;
      case "lastHit":
        add("LastHit", ev.tick, { target: ev.target ?? -1, pos: pos(ev.target), neutral: ev.kind === "neutral", subtype: ev.subtype, denied: ev.denied, credits: f(droneLastHitReward(ev) ?? ev.credits) });
        return;
      case "purchase":
        add("Purchase", ev.tick, { cost: f(ev.cost), refund: f(ev.refund ?? 0) });
        return;
      case "rejected":
        add("Rejected", ev.tick, { command: ev.command, reason: ev.reason });
        return;
      case "matchEnd":
        add("MatchEnded", ev.tick, { draw: ev.winner === "draw", winner: ev.winner === "draw" ? "Neutral" : ev.winner === this.match.team ? "Ally" : "Enemy" });
        return;
      default:
        return;
    }
  }
}

function predictedShot(id: number, subtype: string, team: TeamName, x: number, y: number, dx: number, dy: number, target: number, source: number, program: string): Json {
  return {
    id,
    kind: "Projectile",
    subtype,
    team,
    relation: "Self",
    seat: -1,
    lane: "",
    pos: v2(x, y),
    facing: v2(dx, dy),
    travel: v2(dx, dy),
    speed: 0,
    radius: 0,
    presence: 1,
    predicted: true,
    targetId: target,
    sourceId: source,
    program,
  };
}

function approach(current: number, target: number, seconds: number, rate: number): number {
  const step = rate * seconds;
  return current < target ? Math.min(target, current + step) : Math.max(target, current - step);
}

function channelSeconds(info: ProgramInfo): number {
  const seconds = info.prog.nodes[0]?.p.seconds;
  return typeof seconds === "number" ? seconds : 0;
}

function shapeNumber(st: { shape: object } | null | undefined, key: string): number {
  const v = st ? (st.shape as Record<string, unknown>)[key] : undefined;
  return typeof v === "number" ? v : 0;
}

function buffLeft(m: Match, name: string, ticksLeft: number): number {
  const total = (m.match.balance.objectives as unknown as { buffSeconds?: Record<string, number> }).buffSeconds?.[name];
  return total && total > 0 ? Math.min(1, ticksLeft / (total * m.match.tickRate)) : 1;
}

export type { ViewEvent, PlayerView };
