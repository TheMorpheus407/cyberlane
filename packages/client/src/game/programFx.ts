// What Programs put into the world, drawn every frame as ground holograms (holograms.ts) from the view: zones,
// telegraphs (delayed hits) and traps, travelling shots with the path still ahead of them, wind-ups of visible
// Operatives with their aim, shields, and status glyphs over the health bars (statusMarks.ts). Shape comes from
// the delivery, pattern from the damage type, colour from the team. An enemy announcement (a telegraph, an enemy
// wind-up, an enemy shot) is drawn with the warning style so that it reads at once.
//
// The Program behind a zone or shot is known only if its owner is seen (the view says null otherwise); then the
// pattern falls back to the neutral look, but shape, colour and warning stay.
import type { EntityView, PlayerView, TeamName, ViewEvent, ZoneView } from "@cyberlane/protocol";
import type { ProgramBook, ProgramInfo } from "../programs/model.ts";
import type { ProgramBolt } from "./programLaunch.ts";
import type { FieldKit } from "./field/fieldKit.ts";
import { CAMERA, type CameraRig } from "./camera.ts";
import { lineHandoff } from "./lineHandoff.ts";
import { windupShapes } from "./castPredict.ts";
import { TEAM_COLOR } from "./colors.ts";
import { wallMarks } from "./wallMarks.ts";
import type { HoloLook, HoloShape, HoloStyle, Holograms } from "./holograms.ts";
import { channelLook } from "./uplink.ts";
import type { BuffMark, StatusMarks } from "./statusMarks.ts";

interface Announcement {
  caster: number;
  program: string;
  /** Render tick at which the wind-up ends. */
  until: number;
  start: number;
  aim: "none" | "point" | "ally" | "enemy";
  target: number | null;
  x: number;
  y: number;
}

export interface FxUnit {
  e: EntityView;
  x: number;
  y: number;
}

/** Status glyphs and buff badges sit this far (metres) above the bar's centre, so they keep their place at every zoom. */
const MARK_LIFT = 0.22;
const BAR_HEIGHT: Record<string, number> ={ operative: 2.35, melee: 1.15, ranged: 1.35, siege: 1.65, neutral: 1.7, mech: 4.75, wrecker: 5.75 };
const NO_BUFFS: BuffMark[] = [];

/** What of the own Programs a frame drew (for the release-to-effect measurement). */
export interface OwnDrawn {
  /** Program ids whose wind-up was drawn. */
  windups: string[];
  /** Shots and zones of own Programs, by entity or zone handle. */
  objects: { id: number; program: string }[];
}

export class ProgramFx {
  /** Filled by every draw: the own Programs' wind-ups and objects drawn in this frame. */
  readonly ownDrawn: OwnDrawn = { windups: [], objects: [] };
  private readonly fieldKit?: FieldKit;
  private readonly windowTicks: number;
  attachBolt?: (id: number, source: number | null, bolt: ProgramBolt) => ProgramBolt;
  private readonly holo: Holograms;
  private readonly marks: StatusMarks;
  private readonly book: ProgramBook;
  private readonly casts: Announcement[] = [];
  /** Longest remaining time seen per telegraph, as its total (the view gives only the time left). */
  private readonly telegraphTotal = new Map<number, number>();
  /** Where each plain zone was last drawn: when it ends, its outline flashes and fades instead of vanishing in one frame. */
  private readonly zoneLast = new Map<number, { shape: HoloShape; color: number; look: HoloLook }>();

  /** Full length of each camp buff in ticks (the badges' rings show the share left). Set by the game. */
  buffTicks: Record<string, number> = {};

  private readonly barLift: (id: number) => number;

  constructor(
    holo: Holograms,
    marks: StatusMarks,
    book: ProgramBook,
    fieldKit?: FieldKit,
    windowTicks = 3,
    barLift: (id: number) => number = () => 0,
  ) {
    this.windowTicks = windowTicks;
    this.barLift = barLift;
    this.fieldKit = fieldKit;
    this.holo = holo;
    this.marks = marks;
    this.book = book;
  }

  private buffMarks(buffs: readonly { name: string; ticksLeft: number }[]): BuffMark[] {
    return buffs.map((b) => {
      const full = this.buffTicks[b.name];
      return { name: b.name, left: full ? b.ticksLeft / full : 1 };
    });
  }

  /** A cast event at render time: wind-ups are drawn until they end. */
  onCast(ev: Extract<ViewEvent, { type: "cast" }>): void {
    if (ev.windup <= 0) return;
    this.casts.push({ caster: ev.caster, program: ev.program, until: ev.tick + ev.windup, start: ev.tick, aim: ev.aim, target: ev.target, x: ev.x, y: ev.y });
  }

  /** The Program a seat holds under an id: of its public build, or the innate Uplink every seat holds. */
  private programOf(view: PlayerView, seat: number, id: string | null): ProgramInfo | null {
    if (id === null || seat < 0) return null;
    return this.book.held(view.players[seat]?.build.programs, id);
  }

  private seatOfEntity(view: PlayerView, id: number | null): number {
    if (id === null) return -1;
    const e = view.entities.find((x) => x.id === id);
    return e ? e.seat : -1;
  }

  /**
   * Draws one frame. `shown` is the view at render time (interpolation's earlier view), `units` the interpolated
   * units with their drawn positions, `renderTick` the render time; `selfPos` the predicted own Operative.
   */
  plateOffsets: ReadonlyMap<number, { x: number; y: number }> = new Map();

  draw(
    view: PlayerView,
    shown: PlayerView,
    units: FxUnit[],
    renderTick: number,
    selfPos: { x: number; y: number } | null,
    rig: CameraRig,
    width: number,
    height: number,
    hidden: (handle: number) => boolean = () => false,
    /** The own figure is shown as concealed from the enemy (concealModel.ts): its mark over the bar. */
    selfConcealed = false,
  ): void {
    const myTeam = view.team;
    const selfId = view.self.id;
    this.ownDrawn.windups.length = 0;
    this.ownDrawn.objects.length = 0;
    const pos = new Map<number, { x: number; y: number; r: number }>();
    for (const u of units) pos.set(u.e.id, { x: u.x, y: u.y, r: u.e.radius });
    if (selfPos) pos.set(view.self.id, { x: selfPos.x, y: selfPos.y, r: view.self.radius });

    // Zones, telegraphs and traps.
    this.fieldKit?.begin(performance.now() / 1000, rig.distance <= CAMERA.zoomDefault, shown.zones);
    const live = new Set<number>();
    for (const z of shown.zones) {
      live.add(z.id);
      // An own zone that a prediction (castPredict.ts) already shows is not drawn twice.
      if (hidden(z.id)) continue;
      this.drawZone(view, z, myTeam, pos);
      if (z.sourceId === selfId && z.program !== null) this.ownDrawn.objects.push({ id: z.id, program: z.program });
    }
    this.fieldKit?.end();
    for (const id of this.telegraphTotal.keys()) if (!live.has(id)) this.telegraphTotal.delete(id);
    for (const [id, last] of this.zoneLast) {
      if (live.has(id)) continue;
      this.holo.flash(last.shape, { color: last.color, look: last.look, opacity: 0.9 }, performance.now());
      this.zoneLast.delete(id);
    }

    // Shots, wind-ups, shields, statuses.
    this.marks.begin();
    for (const u of units) {
      const e = u.e;
      if (e.kind === "projectile" && (e.subtype === "program" || e.subtype === "homing")) {
        if (hidden(e.id)) continue;
        this.drawShot(view, e, u.x, u.y, myTeam);
        if (e.sourceId === selfId && e.program !== null) this.ownDrawn.objects.push({ id: e.id, program: e.program });
        continue;
      }
      if (e.kind === "sensor" && e.subtype === "ward") {
        // Subtle surveillance vision ring on the ground beneath hovering Ward drones.
        this.holo.draw({ kind: "ring", x: u.x, y: u.y, inner: 1.48, outer: 1.62 }, { color: TEAM_COLOR[e.team], look: "none", opacity: 0.42 });
        this.holo.draw({ kind: "ring", x: u.x, y: u.y, inner: 0.42, outer: 0.52 }, { color: TEAM_COLOR[e.team], look: "none", opacity: 0.58 });
      }
      if (e.shield > 0) this.holo.draw({ kind: "shield", x: u.x, y: u.y, radius: e.radius + 0.38 }, { color: TEAM_COLOR[e.team], look: "tech", opacity: 0.8 });
      if (e.effects.length > 0) {
        let protColor: number | null = null;
        for (const f of e.effects) {
          if (f.kind === "stasis" || f.kind === "reviving") { protColor = 0xfacc15; break; }
          if (f.kind === "revive") protColor = 0xfde047;
          if (f.kind === "invulnerable") protColor = 0xfef08a;
          else if (f.kind === "untargetable" && protColor === null) protColor = 0xc084fc;
          else if (f.kind === "spell_shield" && protColor === null) protColor = 0x38bdf8;
          else if (f.kind === "health_floor" && protColor === null) protColor = 0xfb7185;
          else if (f.kind === "evasion" && protColor === null) protColor = 0x34d399;
          else if (f.kind === "damage_reduction" && protColor === null) protColor = 0x93c5fd;
          else if ((f.kind === "suppress" || f.kind === "taunt" || f.kind === "forced_attack") && protColor === null) protColor = 0xf43f5e;
          else if (f.kind === "commandeer" && protColor === null) protColor = 0x22d3ee;
          else if (f.kind === "charm" && protColor === null) protColor = 0xf472b6;
          else if ((f.kind === "fear" || f.kind === "polymorph" || f.kind === "tether") && protColor === null) protColor = 0xa855f7;
          else if ((f.kind === "sleep" || f.kind === "ground" || f.kind === "break") && protColor === null) protColor = 0x818cf8;
          else if ((f.kind === "echo" || f.kind === "stick") && protColor === null) protColor = 0xf97316;
          else if (f.kind === "heal_reduction" && protColor === null) protColor = 0x84cc16;
          else if ((f.kind === "stealth" || f.kind === "camouflage" || f.kind === "disguise") && protColor === null) protColor = 0x64748b;
          else if (f.kind === "true_sight" && protColor === null) protColor = 0x22d3ee;
          else if ((f.kind === "terrain_pass" || f.kind === "return_anchor") && protColor === null) protColor = 0x38bdf8;
        }
        if (protColor !== null) {
          this.holo.draw({ kind: "ring", x: u.x, y: u.y, inner: e.radius + 0.16, outer: e.radius + 0.42 }, { color: protColor, look: "none", opacity: 0.85 });
        }
      }
      if (e.casting !== null && e.kind === "operative" && e.team !== myTeam && e.casting.kind === "channel" && channelLook(this.book, view, e) !== "uplink") {
        this.holo.draw({ kind: "ring", x: u.x, y: u.y, inner: e.radius + 0.3, outer: e.radius + 0.55 }, { color: TEAM_COLOR[e.team], look: "none", warn: true, opacity: 0.8 });
      }
      const buffs = e.kind === "operative" && e.buffs.length > 0 ? this.buffMarks(e.buffs) : NO_BUFFS;
      // An ally hidden from the enemy carries the same mark as the own figure (the core tells only the own team).
      const concealed = e.kind === "operative" && e.team === myTeam && e.hidden;
      if ((e.effects.length > 0 || buffs.length > 0 || concealed) && (e.kind === "operative" || e.kind === "drone" || e.kind === "neutral")) {
        const kinds: string[] = concealed ? ["hidden"] : [];
        for (const f of e.effects) if (!kinds.includes(f.kind) && f.kind !== "shield") kinds.push(f.kind);
        if (kinds.length > 0 || buffs.length > 0) {
          const baseH = BAR_HEIGHT[e.kind === "drone" ? (e.subtype === "wrecker" ? "mech" : e.subtype) : e.kind === "neutral" && e.subtype === "wrecker" ? "wrecker" : e.kind] ?? 1.5;
          const h = e.kind === "operative" && e.radius > 0 ? baseH * Math.max(1, e.radius / 0.5) : baseH;
          const p = rig.toScreen(u.x, h + (e.kind === "operative" ? this.barLift(e.id) : 0) + MARK_LIFT, u.y, width, height);
          const offset = this.plateOffsets.get(e.id);
          if (offset) this.marks.mark(p.x + offset.x, p.y + offset.y, kinds, buffs);
        }
      }
    }
    // The own Operative's buffs and its concealment over its bar too (its statuses are on the action bar).
    if (selfPos && view.self.alive && (view.self.buffs.length > 0 || selfConcealed)) {
      const h = BAR_HEIGHT.operative * Math.max(1, view.self.radius / 0.5);
      const p = rig.toScreen(selfPos.x, h + this.barLift(view.self.id) + MARK_LIFT, selfPos.y, width, height);
      const offset = this.plateOffsets.get(selfId);
      if (offset) this.marks.mark(p.x + offset.x, p.y + offset.y, selfConcealed ? ["hidden"] : [], this.buffMarks(view.self.buffs));
    }
    this.marks.end();

    // Wind-ups announced by cast events, drawn at the caster with the cast's aim until the wind-up ends.
    for (let i = this.casts.length - 1; i >= 0; i--) {
      const c = this.casts[i];
      // A new missile enters the interpolation list on the next snapshot after release.
      const bridge = renderTick >= c.until &&
        this.programOf(view, this.seatOfEntity(view, c.caster), c.program)?.shape.kind === "line" &&
        lineHandoff(renderTick, c.until, this.windowTicks, units.some(u => u.e.kind === "projectile" && u.e.sourceId === c.caster && u.e.program === c.program));
      if (renderTick >= c.until && !bridge) {
        this.casts.splice(i, 1);
        continue;
      }
      const caster = pos.get(c.caster);
      if (!caster) continue;
      const seat = this.seatOfEntity(view, c.caster);
      const info = this.programOf(view, seat, c.program);
      const team = (view.entities.find((e) => e.id === c.caster)?.team ?? myTeam) as TeamName | "N";
      const enemy = team !== myTeam;
      const progress = Math.max(0, Math.min(1, (renderTick - c.start) / Math.max(1, c.until - c.start)));
      const style: HoloStyle = { color: TEAM_COLOR[team], look: info?.look ?? "none", opacity: enemy ? 0.9 : 0.6, warn: enemy, progress };
      for (const s of this.windupShapes(info, caster, c, pos)) this.holo.draw(s, style);
      if (c.caster === selfId) this.ownDrawn.windups.push(c.program);
    }
  }

  private windupShapes(info: ProgramInfo | null, caster: { x: number; y: number; r: number }, c: Announcement, pos: Map<number, { x: number; y: number; r: number }>): HoloShape[] {
    const t = c.target !== null ? (pos.get(c.target) ?? null) : null;
    return windupShapes(info?.shape ?? null, caster, { x: c.x, y: c.y }, t, c.target !== null);
  }

  private drawZone(view: PlayerView, z: ZoneView, myTeam: TeamName, pos: Map<number, { x: number; y: number; r: number }>): void {
    const seat = this.seatOfEntity(view, z.sourceId);
    const info = this.programOf(view, seat, z.program);
    const look = info?.look ?? "none";
    const enemy = z.team !== myTeam && z.team !== "N";
    let x = z.x;
    let y = z.y;
    if (z.follows && z.sourceId !== null) {
      const p = pos.get(z.sourceId);
      if (p) {
        x = p.x;
        y = p.y;
      }
    }
    const color = TEAM_COLOR[z.team];
    if (this.fieldKit?.draw(z, x, y)) {
      if (z.kind !== "wall") this.holo.draw({ kind: "ring", x, y, inner: Math.max(0.05, z.radius-0.075), outer: z.radius },
        { color, look: "none", opacity: 0.54 });
      else for (const m of wallMarks(z, x, y, myTeam)) this.holo.draw(m.shape, m.style);
      return;
    }
    if (z.kind === "telegraph") {
      const left = z.ticksLeft ?? 0;
      const total = Math.max(left, this.telegraphTotal.get(z.id) ?? 0);
      this.telegraphTotal.set(z.id, total);
      const progress = total > 0 ? 1 - left / total : 1;
      this.holo.draw({ kind: "circle", x, y, radius: z.radius }, { color, look, opacity: enemy ? 0.95 : 0.7, warn: enemy, progress });
    } else if (z.kind === "trap") {
      this.holo.draw({ kind: "circle", x, y, radius: z.radius }, { color, look, opacity: 0.45 });
    } else if (z.kind === "barrier") {
      this.holo.draw({ kind: "ring", x, y, inner: Math.max(0.2, z.radius - 0.28), outer: z.radius }, { color: 0x38bdf8, look: "tech", opacity: 0.88 });
    } else if (z.kind === "portal") {
      this.holo.draw({ kind: "ring", x, y, inner: Math.max(0.2, z.radius - 0.35), outer: z.radius }, { color: 0xa855f7, look: "tech", opacity: 0.9 });
    } else if (z.kind === "wall") {
      this.holo.draw({ kind: "circle", x, y, radius: z.radius }, { color: 0x94a3b8, look: "kinetic", opacity: 0.9 });
      for (const m of wallMarks(z, x, y, myTeam)) this.holo.draw(m.shape, m.style);
    } else if (z.kind === "pickup") {
      this.holo.draw({ kind: "ring", x, y, inner: Math.max(0.15, z.radius * 0.55), outer: z.radius }, { color: 0x34d399, look: "none", opacity: 0.85 });
    } else if (z.kind === "smoke") {
      this.holo.draw({ kind: "circle", x, y, radius: z.radius }, { color: 0x475569, look: "none", opacity: 0.75 });
    } else if (z.kind === "brush") {
      this.holo.draw({ kind: "circle", x, y, radius: z.radius }, { color: 0x15803d, look: "none", opacity: 0.55 });
    } else if (z.kind === "time_stop") {
      this.holo.draw({ kind: "ring", x, y, inner: Math.max(0.2, z.radius - 0.4), outer: z.radius }, { color: 0xfacc15, look: "tech", opacity: 0.9 });
    } else {
      const shape: HoloShape = { kind: "circle", x, y, radius: z.radius };
      this.holo.draw(shape, { color, look, opacity: 0.6 });
      this.zoneLast.set(z.id, { shape, color, look });
    }
  }

  private drawShot(view: PlayerView, e: EntityView, x: number, y: number, myTeam: TeamName): void {
    const seat = this.seatOfEntity(view, e.sourceId);
    const info = this.programOf(view, seat, e.program);
    const look = info?.look ?? "none";
    const v = Math.sqrt(e.vx * e.vx + e.vy * e.vy);
    const dx = v > 1e-4 ? e.vx / v : 1;
    const dy = v > 1e-4 ? e.vy / v : 0;
    const width = info?.shape.kind === "line" ? info.shape.width : 0.6;
    const color = TEAM_COLOR[e.team];
    const enemy = e.team !== myTeam && e.team !== "N";
    // The path still ahead of an enemy shot: what a player dodges.
    if (enemy && e.rangeLeft > 0.5) this.holo.draw({ kind: "line", x, y, dx, dy, length: e.rangeLeft, width }, { color, look, opacity: 0.4, warn: true });
    const bolt: ProgramBolt = { kind: "bolt", x, y, dx, dy, width };
    this.holo.draw(this.attachBolt?.(e.id, e.sourceId, bolt) ?? bolt, { color, look, opacity: 1 });
  }
}
