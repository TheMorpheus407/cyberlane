// Snapshots on the wire. A view leaves the server in one canonical form (live values rounded to 0.01, entities sorted
// by handle); bots on the server receive exactly this form too, so a bot never knows more than a remote client.
// After the first full snapshot on a connection the server sends deltas: changed fields, new and vanished entities.
import type { EntityView, PlayerInfo, PlayerView, SelfView, StructureView, ViewEvent } from "@cyberlane/sim";
import type { ViewMessage } from "./messages.ts";

/** A player view without its events: the state part, which is delta-encoded. */
export type Snapshot = Omit<PlayerView, "events">;

type Fields<T> = { [K in keyof T]?: T[K] };

export interface SnapshotDelta {
  tick: number;
  window: number;
  timeSeconds: number;
  /** Present only when it changed. */
  winner?: Snapshot["winner"];
  /** Changed fields of the own Operative. */
  self?: Fields<SelfView>;
  /** Changed fields per player, by index into `players`. */
  players?: [number, Fields<PlayerInfo>][];
  /** Changed fields per structure, by index into `structures` (map order, fixed). */
  structures?: [number, Fields<StructureView>][];
  /** Entities that were not in the previous snapshot, in full. */
  add?: EntityView[];
  /** Changed fields of entities that stay, with their handle. */
  upd?: (Fields<EntityView> & { id: number })[];
  /** Handles of entities that are no longer in view. */
  del?: number[];
  /** Zones, telegraphs and traps in view (M3), in full, present only when the list changed. */
  zones?: Snapshot["zones"];
  /** The Relay and the Wrecker (M5), in full, present only when something about them changed. */
  objectives?: Snapshot["objectives"];
}

/** Keys of a snapshot that the delta handles field by field; every other key travels whole when it changed. */
const KEYED = new Set(["tick", "window", "timeSeconds", "winner", "self", "players", "structures", "entities", "seat", "team"]);

/** Rounds to 0.01. Integers pass unchanged; -0 becomes 0, so that a value survives a JSON round trip unchanged. */
export function roundNumber(v: number): number {
  if (Number.isInteger(v)) return v === 0 ? 0 : v;
  const r = Math.round(v * 100) / 100;
  return r === 0 ? 0 : r;
}

/** Fresh deep copy of plain JSON data with every number rounded to 0.01. */
export function roundDeep<T>(value: T): T {
  return copyViewData(value, true);
}

function copyViewData<T>(value: T, round: boolean): T {
  if (typeof value === "number") return (round ? roundNumber(value) : value === 0 ? 0 : value) as T;
  if (value === null || typeof value !== "object") return value;
  if (Array.isArray(value)) return value.map((v) => copyViewData(v, round)) as T;
  const out: Record<string, unknown> = {};
  for (const k of Object.keys(value)) out[k] = copyViewData((value as Record<string, unknown>)[k], round);
  return out as T;
}

/** The canonical wire form of a player view: what a remote client reconstructs and what a server-side bot gets. */
export function wireView(view: PlayerView): { snapshot: Snapshot; events: ViewEvent[] } {
  const { events, self, players, ...state } = view;
  const { build, programs, ...live } = self;
  // Definitions are inputs to price calculation and to the next purchase, including after a fresh connection.
  const snapshot: Snapshot = {
    ...roundDeep(state),
    self: {
      ...roundDeep(live),
      build: copyViewData(build, false),
      programs: programs.map(({ borrowed, ...status }) => ({
        ...roundDeep(status),
        ...(borrowed === undefined ? {} : { borrowed: copyViewData(borrowed, false) }),
      })),
    },
    players: players.map(({ build, ...info }) => ({ ...roundDeep(info), build: copyViewData(build, false) })),
  };
  // Handles are the team's own numbering; sorting by them drops the order of creation, which the view does not
  // otherwise reveal.
  snapshot.entities.sort((a, b) => a.id - b.id);
  return { snapshot, events: roundDeep(events) };
}

export function toPlayerView(snapshot: Snapshot, events: ViewEvent[]): PlayerView {
  return { ...snapshot, events };
}

function sameValue(a: unknown, b: unknown): boolean {
  if (a === b) return true;
  if (typeof a !== "object" || typeof b !== "object" || a === null || b === null) return false;
  return JSON.stringify(a) === JSON.stringify(b);
}

/**
 * A list of records with ids (Program states) that kept its length and ids is sent as a patch: per changed record
 * its index and changed fields. `{ "$p": [[index, fields], ...] }`. Lossless; used only where it is shorter.
 */
interface ListPatch {
  $p: [number, Record<string, unknown>][];
}

function isRecord(v: unknown): v is Record<string, unknown> {
  return typeof v === "object" && v !== null && !Array.isArray(v);
}

function isPatch(v: unknown): v is ListPatch {
  return isRecord(v) && Array.isArray(v.$p) && Object.keys(v).length === 1;
}

function shallowDiff(p: Record<string, unknown>, n: Record<string, unknown>): Record<string, unknown> | null {
  let out: Record<string, unknown> | null = null;
  for (const k of Object.keys(n)) {
    if (sameValue(p[k], n[k])) continue;
    out ??= {};
    out[k] = n[k];
  }
  return out;
}

function listPatch(a: unknown, b: unknown): ListPatch | null {
  if (!Array.isArray(a) || !Array.isArray(b) || a.length !== b.length || a.length === 0) return null;
  const items: [number, Record<string, unknown>][] = [];
  for (let i = 0; i < b.length; i++) {
    const x = a[i];
    const y = b[i];
    if (!isRecord(x) || !isRecord(y) || y.id === undefined || x.id !== y.id) return null;
    const f = shallowDiff(x, y);
    if (f) items.push([i, f]);
  }
  const patch: ListPatch = { $p: items };
  return JSON.stringify(patch).length < JSON.stringify(b).length ? patch : null;
}

/** Fields of `next` that differ from `prev`, or null if none does. Both have the same shape. */
function diffFlat<T extends object>(prev: T, next: T): Fields<T> | null {
  let out: Record<string, unknown> | null = null;
  const p = prev as Record<string, unknown>;
  const n = next as Record<string, unknown>;
  for (const k of Object.keys(n)) {
    if (sameValue(p[k], n[k])) continue;
    out ??= {};
    out[k] = listPatch(p[k], n[k]) ?? n[k];
  }
  return out as Fields<T> | null;
}

/** `old` with the changed fields of a delta laid over it; list patches are applied to the old list. */
function merge<T extends object>(old: T, fields: object): T {
  const out = { ...old } as Record<string, unknown>;
  for (const [k, v] of Object.entries(fields)) {
    const before = out[k];
    if (isPatch(v) && Array.isArray(before)) {
      const list = before.slice();
      for (const [i, f] of v.$p) list[i] = { ...(list[i] as object), ...f };
      out[k] = list;
    } else {
      out[k] = v;
    }
  }
  return out as T;
}

/** True if the two snapshots cannot be bridged by a delta (another seat, or the fixed lists changed length). */
export function needsKeyframe(prev: Snapshot, next: Snapshot): boolean {
  return (
    prev.seat !== next.seat ||
    prev.team !== next.team ||
    prev.players.length !== next.players.length ||
    prev.structures.length !== next.structures.length
  );
}

export function diffSnapshot(prev: Snapshot, next: Snapshot): SnapshotDelta {
  const d: SnapshotDelta = { tick: next.tick, window: next.window, timeSeconds: next.timeSeconds };
  if (next.winner !== prev.winner) d.winner = next.winner;
  const self = diffFlat(prev.self, next.self);
  if (self) d.self = self;
  for (let i = 0; i < next.players.length; i++) {
    const f = diffFlat(prev.players[i], next.players[i]);
    if (f) (d.players ??= []).push([i, f]);
  }
  for (let i = 0; i < next.structures.length; i++) {
    const f = diffFlat(prev.structures[i], next.structures[i]);
    if (f) (d.structures ??= []).push([i, f]);
  }
  const before = new Map<number, EntityView>();
  for (const e of prev.entities) before.set(e.id, e);
  for (const e of next.entities) {
    const old = before.get(e.id);
    if (!old) {
      (d.add ??= []).push(e);
      continue;
    }
    before.delete(e.id);
    const f = diffFlat(old, e);
    if (f) (d.upd ??= []).push({ ...f, id: e.id });
  }
  for (const id of before.keys()) (d.del ??= []).push(id);
  // Whole-value fields (zones, and whatever a later milestone adds to the view): sent when they changed, so that
  // a field the delta does not know is never silently frozen at its keyframe value.
  const p = prev as unknown as Record<string, unknown>;
  const n = next as unknown as Record<string, unknown>;
  const out = d as unknown as Record<string, unknown>;
  for (const k of Object.keys(n)) {
    if (KEYED.has(k) || sameValue(p[k], n[k])) continue;
    out[k] = n[k];
  }
  return d;
}

/**
 * Applies a delta and returns the new snapshot. `prev` is not changed; unchanged entities, players and structures
 * are shared with it, so snapshots must be treated as immutable.
 */
export function applyDelta(prev: Snapshot, d: SnapshotDelta): Snapshot {
  const players = prev.players.slice();
  for (const [i, f] of d.players ?? []) if (players[i]) players[i] = merge(players[i], f);
  const structures = prev.structures.slice();
  for (const [i, f] of d.structures ?? []) if (structures[i]) structures[i] = merge(structures[i], f);
  const byId = new Map<number, EntityView>();
  for (const e of prev.entities) byId.set(e.id, e);
  for (const id of d.del ?? []) byId.delete(id);
  for (const u of d.upd ?? []) {
    const old = byId.get(u.id);
    if (old) byId.set(u.id, merge(old, u));
  }
  for (const e of d.add ?? []) byId.set(e.id, e);
  const entities = Array.from(byId.values()).sort((a, b) => a.id - b.id);
  const whole: Record<string, unknown> = {};
  const raw = d as unknown as Record<string, unknown>;
  for (const k of Object.keys(raw)) if (!KEYED.has(k) && k !== "add" && k !== "upd" && k !== "del") whole[k] = raw[k];
  return {
    ...prev,
    ...(whole as Partial<Snapshot>),
    tick: d.tick,
    window: d.window,
    timeSeconds: d.timeSeconds,
    winner: d.winner !== undefined ? d.winner : prev.winner,
    self: d.self ? merge(prev.self, d.self) : prev.self,
    players,
    structures,
    entities,
  };
}

/** Server side, one per connection: turns snapshots into view messages, full the first time, deltas after that. */
export class ViewEncoder {
  private prev: Snapshot | null = null;

  /** The next message will carry a full snapshot (new connection, reconnect, or a skipped message). */
  reset(): void {
    this.prev = null;
  }

  message(snapshot: Snapshot, events: ViewEvent[]): ViewMessage {
    const prev = this.prev;
    this.prev = snapshot;
    if (!prev || needsKeyframe(prev, snapshot)) return { t: "view", key: true, s: snapshot, e: events };
    return { t: "view", key: false, s: diffSnapshot(prev, snapshot), e: events };
  }
}

/** Client side: rebuilds full views from view messages. Returns null for a delta without a base. */
export class ViewDecoder {
  snapshot: Snapshot | null = null;

  reset(): void {
    this.snapshot = null;
  }

  apply(msg: ViewMessage): PlayerView | null {
    if (msg.key) {
      this.snapshot = msg.s as Snapshot;
    } else {
      if (!this.snapshot) return null;
      this.snapshot = applyDelta(this.snapshot, msg.s as SnapshotDelta);
    }
    return toPlayerView(this.snapshot, msg.e);
  }
}
