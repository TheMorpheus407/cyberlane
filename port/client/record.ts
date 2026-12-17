// The client's oracle recorder: plays the TypeScript client without a browser against the real match server and
// writes a tape. A tape holds, per drawn frame, everything that went into the client (the seconds, the intents,
// what the socket delivered) and everything that came out (the messages it sent, and the seam's frame as one value
// hash per part). The C++ client replays the "in" half and must give the "out" half (native/client is a function
// of its inputs; nothing in it reads a clock).
//
//   node --import ./port/client/lib/register.mjs port/client/record.ts [--scenario skirmish] [--seconds 90]
//        [--seed 7] [--out native/tests/client/tapes/skirmish.tape.jsonl.xz] [--dump 600] [--check]
//
// --dump N   also writes every N-th frame in full beside the tape (<tape>.frames.jsonl), for reading.
// --check    records again and compares with the tape on disk; exit 1 when they differ.
// CL_TS_ROOT=<dir with packages/ of another branch> records that branch's client and server (lib/roots.mjs).
//
// How the run is made repeatable although the server speaks over a real socket: the server's matches run on a
// clock this file moves (the server's own MatchClock seam), the hand that plays is a function of the frames it
// sees and of a seed, and after everything handed to the server this file waits for the server's answer to a ping
// of its own before it moves on, so that a message is never still on its way when the clock advances. Arrival
// times at the client are the clock's time plus a delay drawn from the seed (lagLink.ts does the same for the
// prediction tests). The session token and the room code, which the server draws at random, are written as fixed
// words.
import { spawnSync } from "node:child_process";
import { cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { startServer } from "@cyberlane/server";
import { WebSocket } from "ws";
import { firstDifference, valueHash } from "../oracle/lib/hash.ts";
import { clientNow, HeadlessClient } from "./headless/client.ts";
import type { Store, Transport, TransportEvent } from "./headless/connection.ts";
import type { PlayerIntent } from "./headless/session.ts";
import { ManualClock } from "@tree/packages/server/test/clock.ts";

const args = process.argv.slice(2);
const arg = (name: string, fallback: string): string => {
  const at = args.indexOf(`--${name}`);
  return at >= 0 ? args[at + 1] : fallback;
};
const scenario = arg("scenario", "skirmish");
const seconds = Number(arg("seconds", "120"));
const seed = Number(arg("seed", "7"));
const out = arg("out", join("native", "tests", "client", "tapes", `${scenario}.tape.jsonl.xz`));
const dumpEvery = Number(arg("dump", "0"));
const check = args.includes("--check");
// --explain <failed-frame.json>: the frame the C++ client got wrong (written by native/tests/client/tape.test.cpp); the
// reference's frame of the same number is recorded again and the first difference of every part is printed.
const explain = args.includes("--explain") ? (JSON.parse(readFileSync(arg("explain", ""), "utf8")) as { f: number; frame: Record<string, unknown> }) : null;
let explained: Record<string, unknown> | null = null;

const FRAME = 1 / 60;
const LAG_MS = 45;

// The three translated files that read the time read the client's (headless/client.ts clientNow).
performance.now = () => clientNow();

function rng(s: number): () => number {
  let a = s >>> 0;
  return () => {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

/** The socket between the client and the real server, with a delay each way and a clock that this file moves. */
class Wire implements Transport {
  private ws: WebSocket | null = null;
  private readonly inbox: { at: number; ev: TransportEvent }[] = [];
  private readonly outbox: { at: number; text: string }[] = [];
  private lastDown = 0;
  private lastUp = 0;
  private barrier = -1;
  private waiting: (() => void) | null = null;
  private readonly delay = rng(seed * 31 + 1);
  now = 0;
  private greeted = false;
  private fixed: [string, string][] = [];

  private lag(last: number): number {
    return Math.max(last, this.now + LAG_MS + this.delay() * LAG_MS);
  }

  open(url: string): void {
    const ws = new WebSocket(url);
    this.ws = ws;
    this.greeted = false;
    ws.on("open", () => {
      this.lastDown = this.lag(this.lastDown);
      this.inbox.push({ at: this.lastDown, ev: { kind: "open" } });
      this.wake();
    });
    ws.on("message", (data) => {
      let text = String(data);
      const msg = JSON.parse(text) as { t: string; c?: number; token?: string; room?: { code: string } };
      if (msg.t === "pong" && (msg.c as number) < 0) {
        if (msg.c === this.barrier) this.wake();
        return;
      }
      if (msg.t === "welcome" && msg.token) this.fixed.push([msg.token, "TOKEN"]);
      if (msg.t === "room" && msg.room) this.fixed.push([msg.room.code, "ROOM"]);
      for (const [from, to] of this.fixed) text = text.split(from).join(to);
      this.lastDown = this.lag(this.lastDown);
      this.inbox.push({ at: this.lastDown, ev: { kind: "message", text } });
    });
    ws.on("close", (code) => {
      this.lastDown = this.lag(this.lastDown);
      this.inbox.push({ at: this.lastDown, ev: { kind: "close", code } });
      this.wake();
    });
  }

  private wake(): void {
    const w = this.waiting;
    this.waiting = null;
    w?.();
  }

  send(text: string): void {
    for (const [from, to] of this.fixed) text = text.split(to).join(from);
    this.lastUp = this.lag(this.lastUp);
    this.outbox.push({ at: this.lastUp, text });
  }

  close(): void {
    this.ws?.removeAllListeners();
    this.ws?.close();
    this.ws = null;
  }

  poll(): TransportEvent[] {
    const due: TransportEvent[] = [];
    while (this.inbox.length > 0 && this.inbox[0].at <= this.now) due.push((this.inbox.shift() as { ev: TransportEvent }).ev);
    return due;
  }

  /** Hands the server what has reached it by now and waits until it has answered all of it. */
  async flush(): Promise<void> {
    const ws = this.ws;
    if (!ws) return;
    if (ws.readyState === 0) await new Promise<void>((resolve) => (this.waiting = resolve));
    if (ws.readyState !== 1) return;
    while (this.outbox.length > 0 && this.outbox[0].at <= this.now) {
      ws.send((this.outbox.shift() as { text: string }).text);
      this.greeted = true;
    }
    // The server answers nothing before the hello: until it is on the wire there is nothing to wait for.
    if (!this.greeted) return;
    this.barrier--;
    const done = new Promise<void>((resolve) => (this.waiting = resolve));
    ws.send(JSON.stringify({ t: "ping", c: this.barrier }));
    await done;
  }
}

class MemoryStore implements Store {
  private readonly values = new Map<string, string>();
  get(key: string): string | null {
    return this.values.get(key) ?? null;
  }
  set(key: string, value: string): void {
    this.values.set(key, value === this.values.get(key) ? value : value);
  }
}

type Frame = Record<string, unknown> & { screen: string };
interface Vec { x: number; y: number }
interface FrameEntity { id: number; kind: string; relation: string; pos: Vec; inert: boolean; integrity?: number }

/** Every row of the sheet that has a step, wherever it stands (stats, slots, the open drawer's offers). */
function stepRows(sheet: unknown): { rowKey: string; up: { lock: string | null } | null; down: { lock: string | null } | null }[] {
  const out: { rowKey: string; up: { lock: string | null } | null; down: { lock: string | null } | null }[] = [];
  const walk = (v: unknown) => {
    if (Array.isArray(v)) v.forEach(walk);
    else if (v && typeof v === "object") {
      const o = v as Record<string, unknown>;
      if (typeof o.rowKey === "string" && ("up" in o || "down" in o || "offer" in o)) out.push({ rowKey: o.rowKey, up: ((o.up ?? o.offer) as { lock: string | null } | null) ?? null, down: (o.down as { lock: string | null } | null) ?? null });
      for (const [k, x] of Object.entries(o)) if (k !== "navRows") walk(x);
    }
  };
  walk(sheet);
  return out;
}

// The sheet as the tour below reads it: what sheetModel.ts's view holds, as plain data (interface.ts `plain`).
interface TourOffer { id: string; price: number; lock: string | null }
interface TourChoice { rowKey: string; offer: TourOffer; family?: string }
interface TourStep { rowKey: string; scalingRowKey: string; scalingOpen: boolean; availableScaling: unknown[] }
interface TourProgram {
  kind: string;
  rowKey: string;
  programId: string;
  expanded: boolean;
  headerDownSells: boolean;
  removeOffer: TourOffer | null;
  addEffectsRowKey: string;
  addEffectsOpen: boolean;
  additionRows: TourChoice[];
  additionFamilies: { id: string }[];
  additionGroups: { items: TourChoice[] }[];
  scalingRowKey: string;
  scalingOpen: boolean;
  uninvestedScalingRows: TourStep[];
  rechargeAddRowKey: string;
  rechargeAddOpen: boolean;
  rechargeChoices: TourChoice[];
  rechargeSources: { rowKey: string; remove: TourOffer | null }[];
  effects: { rowKey: string; expanded: boolean; remove: TourOffer | null; params: TourStep[] }[];
  activeRows: TourStep[];
}
interface TourSheet {
  addPassiveRowKey: string;
  totalPassiveOffers: number;
  passiveFamilies: { id: string }[];
  passiveGroups: { items: TourChoice[] }[];
  programSlots: TourProgram[];
}

/** The cheapest offer that can be taken now (an offer short of Credits carries its lock). */
function cheapest<T extends { offer: TourOffer }>(items: T[]): T | undefined {
  return items.filter((c) => !c.offer.lock).sort((a, b) => a.offer.price - b.offer.price)[0];
}

/** The parameter rows of an open Program the sheet draws, each with its `+ scaling`. */
function tourSteps(eq: TourProgram): TourStep[] {
  return [...eq.activeRows, ...eq.effects.filter((e) => e.expanded).flatMap((e) => e.params), ...(eq.scalingOpen ? eq.uninvestedScalingRows : [])];
}

/**
 * The tour of the third shop visit: every kind of button inside a row once, as a player clicks them (ShopRowChoice,
 * ShopRowQuery; the rows' names as the seam makes them, native/client/seam/seamFrame.cpp). One step per call; a step
 * that finds nothing to press says nothing.
 */
const TOUR: ((s: TourSheet, eq: TourProgram | undefined) => PlayerIntent[])[] = [
  // `+ add passive`, a family chip, the same chip again (back to All), the cheapest passive or the toggle closed again.
  (s) => (s.totalPassiveOffers > 0 ? [{ type: "ShopRowChoice", row: s.addPassiveRowKey, id: s.addPassiveRowKey }] : []),
  (s) => (s.passiveFamilies[1] ? [{ type: "ShopRowChoice", row: "family:passives", id: s.passiveFamilies[1].id }] : []),
  (s) => (s.passiveFamilies[1] ? [{ type: "ShopRowChoice", row: "family:passives", id: s.passiveFamilies[1].id }] : []),
  (s) => {
    const c = cheapest(s.passiveGroups.flatMap((g) => g.items));
    return c ? [{ type: "ShopStep", row: c.rowKey, up: true }] : [{ type: "ShopRowChoice", row: s.addPassiveRowKey, id: s.addPassiveRowKey }];
  },
  // The first Program opened, `+ add effect`, the family of its cheapest effect, that effect.
  (_s, eq) => (eq && !eq.expanded ? [{ type: "ShopRowToggle", row: eq.rowKey }] : []),
  (_s, eq) => (eq?.expanded && eq.additionRows.length > 0 ? [{ type: "ShopRowChoice", row: `actions:${eq.rowKey}`, id: eq.addEffectsRowKey }] : []),
  (_s, eq) => {
    const c = eq?.addEffectsOpen ? cheapest(eq.additionRows) : undefined;
    return eq && c?.family && eq.additionFamilies.length > 1 ? [{ type: "ShopRowChoice", row: `family:add:${eq.programId}`, id: c.family }] : [];
  },
  (_s, eq) => {
    const c = eq?.addEffectsOpen ? cheapest(eq.additionGroups.flatMap((g) => g.items)) : undefined;
    return c ? [{ type: "ShopStep", row: c.rowKey, up: true }] : [];
  },
  // `+ tuning`, a parameter's `+ scaling` and the search box of its list.
  (_s, eq) => (eq?.expanded && eq.uninvestedScalingRows.length > 0 ? [{ type: "ShopRowChoice", row: `actions:${eq.rowKey}`, id: eq.scalingRowKey }] : []),
  (_s, eq) => {
    const p = eq?.expanded ? tourSteps(eq).find((r) => r.availableScaling.length > 0) : undefined;
    return p ? [{ type: "ShopRowChoice", row: p.scalingRowKey, id: p.scalingRowKey }] : [];
  },
  (_s, eq) => {
    const p = eq?.expanded ? tourSteps(eq).find((r) => r.scalingOpen && r.availableScaling.length > 0) : undefined;
    return p ? [{ type: "ShopRowQuery", row: `search:${p.scalingRowKey}`, text: "ra" }] : [];
  },
  // An open effect taken out by its Remove.
  (_s, eq) => {
    const e = eq?.expanded ? eq.effects.find((x) => x.expanded && x.remove && !x.remove.lock) : undefined;
    return e?.remove ? [{ type: "ShopRowChoice", row: `foot:${e.rowKey}`, id: e.remove.id }] : [];
  },
  // A recharge source added and taken out again by its ×.
  (_s, eq) => (eq?.expanded && eq.rechargeChoices.length > 0 && !eq.rechargeAddOpen ? [{ type: "ShopRowToggle", row: eq.rechargeAddRowKey }] : []),
  (_s, eq) => {
    const c = eq?.rechargeAddOpen ? cheapest(eq.rechargeChoices) : undefined;
    return c ? [{ type: "ShopStep", row: c.rowKey, up: true }] : [];
  },
  (_s, eq) => {
    const r = eq?.expanded ? eq.rechargeSources.find((x) => x.remove && !x.remove.lock) : undefined;
    return r?.remove ? [{ type: "ShopRowChoice", row: r.rowKey, id: r.remove.id }] : [];
  },
  // `Editor ›` and back to the sheet; then the Program's sale, where the row's minus does not sell it already.
  (_s, eq) => (eq?.expanded ? [{ type: "ShopRowChoice", row: `actions:${eq.rowKey}`, id: "editor" }] : []),
  () => [{ type: "EditorOpen", open: false }],
  (_s, eq) => (eq?.expanded && eq.removeOffer && !eq.headerDownSells && !eq.removeOffer.lock ? [{ type: "ShopRowChoice", row: `actions:${eq.rowKey}`, id: eq.removeOffer.id }] : []),
];

/**
 * The hand of the scenario "skirmish": a quick match against bots on the first mode the server offers. It loads in
 * a second, walks down its lane, attacks what it meets, places attack-moves, stops, holds the right button, and
 * uses the Uplink now and then; all of it decided from the frame it was shown and from the seed.
 */
function skirmish(random: () => number): (frame: Frame, index: number) => PlayerIntent[] {
  let asked = false;
  let loaded = 0;
  let next = 0;
  let holding = 0;
  // Whether the own Operative has gone offline once on its walk into the enemy's base.
  let fell = false;
  let shopping = 0;
  let nextShop = 0;
  let homeStep = 0;
  let drawerVisits = 0;
  let edited = 0;
  let toured = 0;
  const speaking: { serial: number; start: number; end: number }[] = [];
  let drawerOpened = false;
  let programs = 0;
  let home: Vec | null = null;
  let bought = 0;
  return (frame, index) => {
    const intents: PlayerIntent[] = [];
    // What the audio module would report: a spoken line starts in the frame after it was handed out and ends 1.2 s later.
    const audio = frame.audio as { lines?: { serial: number }[] } | undefined;
    for (const line of audio?.lines ?? []) speaking.push({ serial: line.serial, start: index + 1, end: index + 73 });
    for (const s of speaking) {
      if (s.start === index) intents.push({ type: "SpeechStarted", serial: s.serial });
      if (s.end === index) intents.push({ type: "SpeechEnded", serial: s.serial });
    }
    if (frame.screen === "Home" && !asked) {
      // At home: a build order of two steps, named, saved and put in force; then a quick match.
      const orders = frame.orders as { figure?: string; rows?: { id: string }[] } | undefined;
      homeStep++;
      // In the order's editor the passives' drawer is opened, filtered by a family chip, shown whole again by the
      // same chip and closed: the buttons inside the sheet's rows there (ShopRowChoice), with nothing bought.
      const sheet = (frame.shop as { sheet?: TourSheet } | null)?.sheet;
      const family = sheet?.passiveFamilies[1]?.id;
      if (sheet && (homeStep === 2 || homeStep === 8)) intents.push({ type: "ShopRowChoice", row: sheet.addPassiveRowKey, id: sheet.addPassiveRowKey });
      if (family && (homeStep === 4 || homeStep === 6)) intents.push({ type: "ShopRowChoice", row: "family:passives", id: family });
      if (homeStep === 1) intents.push({ type: "SetName", name: "Tape" }, { type: "OrderNew" });
      if (homeStep === 3 || homeStep === 5) intents.push({ type: "ShopStep", row: "stat:weapon", up: true });
      if (homeStep === 7) intents.push({ type: "OrderName", text: "Tape order" });
      if (homeStep === 9) intents.push({ type: "OrderSave" }, { type: "OrderClose" });
      // The tile's chooser names the Operative it was drawn for (OrderTile.cpp); the first order saved is in force
      // for it already, so this choice changes nothing and only proves the chooser is there at home.
      if (homeStep === 11 && orders?.figure && orders.rows?.[0]) intents.push({ type: "OrderChoose", figure: orders.figure, id: orders.rows[0].id });
      if (homeStep === 13) {
        asked = true;
        intents.push({ type: "QuickPlay" });
      }
    }
    if (frame.screen === "Loading") {
      loaded = Math.min(1, loaded + 1 / 60);
      const done = Math.round(loaded * 40);
      intents.push({ type: "LoadingProgress", modelsDone: done, modelsTotal: 40, soundsDone: done, soundsTotal: 40, built: loaded >= 0.6 ? 1 : 0, warm: Math.max(0, (loaded - 0.6) / 0.3), settled: loaded >= 1, ready: loaded >= 1 });
    }
    if (frame.screen !== "Match") return intents;
    const self = frame.self as { alive: boolean; entity: number } | undefined;
    const entities = (frame.entities ?? []) as FrameEntity[];
    const map = frame.map as { width: number; height: number };
    const me = entities.find((e) => e.id === self?.entity);
    // In the shop: open it, take steps up on rows that can be paid for, one step down, close it.
    const shop = frame.shop as { open: boolean; canShop: boolean; phase: string; sheet?: unknown } | undefined;
    const selfShop = frame.self as { canShop?: boolean } | undefined;
    if (shop && shopping > 0) {
      shopping--;
      if (!shop.open) {
        if (shopping > 0) intents.push({ type: "ShopToggle", open: true });
        return intents;
      }
      if (shopping === 0) {
        intents.push({ type: "ShopToggle", open: false });
        return intents;
      }
      if (!drawerOpened) {
        // The first visit opens the starter drawer of the first slot, so that a Program is among the offers.
        drawerOpened = true;
        intents.push({ type: "ShopRowToggle", row: "slot:0" });
        return intents;
      }
      // The third visit presses the buttons inside the rows (TOUR), a step every six frames once no purchase is on its way.
      if (drawerVisits >= 3 && toured < TOUR.length) {
        if (shopping % 6 !== 0 || shop.phase !== "idle" || !shop.sheet) return intents;
        const sheet = shop.sheet as TourSheet;
        intents.push(...TOUR[toured](sheet, sheet.programSlots.find((s) => s.kind === "equipped")));
        toured++;
        return intents;
      }
      // The second visit looks into the advanced editor: opens the first Program, changes its cast time, takes it back, leaves.
      const programs = ((frame.editor as { programs?: { id: string }[] } | undefined)?.programs ?? []);
      if (drawerVisits >= 2 && edited < 7 && shopping < 120 && shopping % 6 === 0) {
        edited++;
        if (edited === 1) intents.push({ type: "EditorOpen", open: true });
        else if (edited === 2) {
          if (programs[0]) intents.push({ type: "EditorEdit", id: programs[0].id });
          else edited--;
        }
        else if (edited === 3) intents.push({ type: "EditorSetNumber", path: "root", param: "castTime", set: true, value: 0.5 });
        else if (edited === 4) intents.push({ type: "EditorUndo" });
        else if (edited === 5) intents.push({ type: "EditorBack" });
        else if (edited === 6) intents.push({ type: "EditorOpen", open: false });
        return intents;
      }
      if (shop.phase === "idle" && shopping % 12 === 0 && shop.sheet) {
        const rows = stepRows(shop.sheet);
        const down = bought >= 3 && shopping < 40 ? rows.filter((r) => r.down && !r.down.lock) : [];
        const up = rows.filter((r) => r.up && !r.up.lock);
        if (down.length > 0) {
          intents.push({ type: "ShopStep", row: down[Math.floor(random() * down.length)].rowKey, up: false });
          bought = 0;
        } else if (up.length > 0) {
          // A Program first, while the first slot is empty; then whatever can be paid for.
          const starter = programs === 0 ? up.find((r) => !r.rowKey.startsWith("stat:")) : undefined;
          if (starter) programs++;
          intents.push({ type: "ShopStep", row: (starter ?? up[Math.floor(random() * up.length)]).rowKey, up: true });
          bought++;
        }
      }
      return intents;
    }
    if (shop && !shop.open && selfShop?.canShop && index >= nextShop) {
      nextShop = index + 1500;
      drawerVisits++;
      // The tour of the third visit needs longer: four purchases among its steps.
      shopping = drawerVisits === 3 ? 420 : 150;
      return intents;
    }
    if (index % 900 === 450) intents.push({ type: "ScoreboardHeld", held: true });
    if (index % 900 === 480) intents.push({ type: "ScoreboardHeld", held: false });
    if (self && !self.alive && index >= 3300) fell = true;
    if (!self?.alive || !me) return intents;
    home ??= { x: me.pos.x, y: me.pos.y };
    // Once, the way home by the Uplink: the key, then nearly five seconds without an order (the Uplink has its charge after 45 s), so that the channel completes.
    if (index >= 3000 && index < 3300) {
      if (index === 3000) intents.push({ type: "Stop" });
      if (index === 3010) intents.push({ type: "UplinkKey" });
      return intents;
    }
    // Once, a walk into the enemy's base: the own Operative goes offline there and comes back. The walk lasts until it
    // has fallen (the twenty seconds it had before end in the middle of the lane, which a hand may survive: with the
    // Cores at the plazas' front since 2026-11-25 this one did), at most fifty seconds.
    const walking = index >= 3300 && !fell && index < 6300;
    if (walking && index % 45 === 0) {
      intents.push({ type: "MoveTo", pos: { x: map.width - home.x, y: map.height - home.y }, held: false });
      return intents;
    }
    if (walking) return intents;
    if (holding > 0) {
      holding--;
      intents.push({ type: "MoveTo", pos: { x: me.pos.x + 6 * Math.cos(index / 20), y: me.pos.y + 6 * Math.sin(index / 20) }, held: true });
      return intents;
    }
    // A last hit whenever one is to be had: an enemy Drone within ten metres that two attacks end (the tape
    // must hold Credits floating up from a kill; a hand that only pokes at the nearest foe seldom takes one).
    if (index % 15 === 0) {
      const low = entities
        .filter((e) => e.relation === "Enemy" && e.kind === "Drone" && !e.inert && (e.integrity ?? Infinity) <= 110 && Math.hypot(e.pos.x - me.pos.x, e.pos.y - me.pos.y) <= 10)
        .sort((a, b) => a.id - b.id)[0];
      if (low) {
        intents.push({ type: "Pointer", ground: low.pos, hovered: low.id, onMap: true }, { type: "AttackUnit", target: low.id });
        next = index + 60;
        return intents;
      }
    }
    if (index < next) return intents;
    next = index + 20 + Math.floor(random() * 70);
    const foes = entities.filter((e) => e.relation === "Enemy" && !e.inert && (e.kind === "Drone" || e.kind === "Operative" || e.kind === "Neutral"));
    foes.sort((a, b) => Math.hypot(a.pos.x - me.pos.x, a.pos.y - me.pos.y) - Math.hypot(b.pos.x - me.pos.x, b.pos.y - me.pos.y) || a.id - b.id);
    const foe = foes[0];
    const centre = { x: map.width / 2 + (random() - 0.5) * 16, y: map.height / 2 + (random() - 0.5) * 16 };
    const roll = random();
    intents.push({ type: "Pointer", ground: foe ? foe.pos : centre, hovered: foe ? foe.id : -1, onMap: true });
    if (foe && roll < 0.4) intents.push({ type: "AttackUnit", target: foe.id });
    else if (roll < 0.6) intents.push({ type: "MoveTo", pos: centre, held: false });
    else if (roll < 0.72) intents.push({ type: "AttackMoveMode", on: true }, { type: "AttackMoveTo", pos: centre, target: foe && random() < 0.5 ? foe.id : -1 });
    else if (roll < 0.8) intents.push({ type: "Stop" });
    else if (roll < 0.9) {
      intents.push({ type: "MoveTo", pos: { x: me.pos.x + 4, y: me.pos.y }, held: false });
      holding = 30;
    } else if (roll < 0.93 && index > 4600) intents.push({ type: "UplinkKey" });
    else if (roll < 0.93) intents.push({ type: "Stop" });
    else intents.push({ type: "ProgramDown", slot: 0, key: "Q", shopKey: "B" }, { type: "ProgramUp", slot: 0 });
    return intents;
  };
}

interface FrameStructure { id: number; relation: string; pos: Vec; status: string; kind: string }

/**
 * The hand of the scenario "victory": a duel on the smallest mode, on a server whose structures fall to a few hits
 * (see victoryContent). It chooses the mode, walks down the lane hitting the nearest enemy structure that stands,
 * wins, reads the result for four seconds and leaves to the home screen. Before it sets out it stands a second in its
 * base (the guides of a first match show), buys a Program on the fourth key, the ultimate's, and casts it with the
 * key held for a third of a second (the first-cast guide, and the toast that counts down to its charge); twenty
 * seconds on, with the charge there, it casts it (the banner of an own ultimate).
 */
function victory(random: () => number): (frame: Frame, index: number) => PlayerIntent[] {
  let homeStep = 0;
  let loaded = 0;
  let result = 0;
  let left = false;
  let inRoom = 0;
  let home: Vec | null = null;
  let opening = 0;
  let ultimate = false;
  let played = 0;
  return (frame, index) => {
    const intents: PlayerIntent[] = [];
    if (frame.screen === "Home" && !left) {
      homeStep++;
      if (homeStep === 1) intents.push({ type: "SetName", name: "Tape" });
      // The settings desk on the way: a toggle, a slider, a key bound anew.
      if (homeStep === 2) intents.push({ type: "SettingSet", id: "screenShake", on: false, value: 0, choice: "" }, { type: "SettingSet", id: "panSpeed", on: false, value: 48, choice: "" });
      if (homeStep === 3) intents.push({ type: "ChooseMode", id: "1v1" });
      if (homeStep === 4) intents.push({ type: "KeyBind", action: "stop", key: "KeyH", shift: false });
      if (homeStep === 6) intents.push({ type: "QuickPlay" });
    }
    if (frame.screen === "Loading") {
      loaded = Math.min(1, loaded + 1 / 60);
      const done = Math.round(loaded * 40);
      intents.push({ type: "LoadingProgress", modelsDone: done, modelsTotal: 40, soundsDone: done, soundsTotal: 40, built: loaded >= 0.6 ? 1 : 0, warm: Math.max(0, (loaded - 0.6) / 0.3), settled: loaded >= 1, ready: loaded >= 1 });
    }
    if (frame.screen === "Result") {
      result++;
      if (result === 120) intents.push({ type: "ScoreboardHeld", held: true });
      if (result === 180) intents.push({ type: "ScoreboardHeld", held: false });
      if (result === 200) intents.push({ type: "KeysReset" }, { type: "SettingSet", id: "damageNumbers", on: false, value: 0, choice: "" });
      if (result === 240) {
        left = true;
        intents.push({ type: "LeaveMatch" });
      }
    }
    // Back in the room the match was started from: a second there, then home.
    if (frame.screen === "Room" && left && ++inRoom === 60) intents.push({ type: "RoomLeave" });
    if (frame.screen !== "Match") return intents;
    const self = frame.self as { alive: boolean; entity: number } | undefined;
    const entities = (frame.entities ?? []) as FrameEntity[];
    const map = frame.map as { width: number; height: number };
    const me = entities.find((e) => e.id === self?.entity);
    if (!self?.alive || !me) return intents;
    home ??= { x: me.pos.x, y: me.pos.y };
    if (opening < 150) {
      opening++;
      const shop = frame.shop as { open: boolean; phase: string; sheet?: unknown } | undefined;
      if (opening === 60) intents.push({ type: "ShopToggle", open: true });
      if (opening === 66) intents.push({ type: "ShopRowToggle", row: "slot:3" });
      if (opening > 70 && opening < 100 && opening % 6 === 0 && !ultimate && shop?.open && shop.phase === "idle" && shop.sheet) {
        const offer = stepRows(shop.sheet).find((r) => r.up && !r.up.lock && !r.rowKey.startsWith("stat:"));
        if (offer) {
          ultimate = true;
          intents.push({ type: "ShopStep", row: offer.rowKey, up: true });
        }
      }
      if (opening === 110) intents.push({ type: "ShopToggle", open: false });
      if (opening === 120) intents.push({ type: "Pointer", ground: { x: me.pos.x + (me.pos.x < map.width / 2 ? 3 : -3), y: me.pos.y }, hovered: -1, onMap: true }, { type: "ProgramDown", slot: 3, key: "R", shopKey: "P" });
      if (opening === 140) intents.push({ type: "ProgramUp", slot: 3 });
      return intents;
    }
    // Twenty seconds on the Program has its charge: the key again, held for six frames without another order (an order ends the aim).
    played++;
    if (played === 1200) intents.push({ type: "ProgramDown", slot: 3, key: "R", shopKey: "P" });
    if (played === 1206) intents.push({ type: "ProgramUp", slot: 3 });
    if (played >= 1200 && played <= 1206) return intents;
    if (index % 40 !== 0) return intents;
    const standing = ((frame.structures ?? []) as FrameStructure[]).filter((s) => s.relation === "Enemy" && s.status !== "Destroyed" && s.status !== "Down");
    standing.sort((a, b) => Math.hypot(a.pos.x - me.pos.x, a.pos.y - me.pos.y) - Math.hypot(b.pos.x - me.pos.x, b.pos.y - me.pos.y) || a.id - b.id);
    const next = standing[0];
    if (next && random() < 0.9) {
      intents.push({ type: "Pointer", ground: next.pos, hovered: next.id, onMap: true }, { type: "AttackUnit", target: next.id, pos: next.pos });
    } else {
      intents.push({ type: "MoveTo", pos: { x: map.width - home.x, y: map.height - home.y }, held: false });
    }
    return intents;
  };
}

/**
 * The content the server of "victory" runs on: the repository's, with every mode's structures weak and harmless, so
 * that a match is won in a minute. The match's start message carries this balance to the client, as it carries any.
 */
function victoryContent(): string {
  const dir = mkdtempSync(join(tmpdir(), "cl-tape-content-"));
  cpSync("content", dir, { recursive: true });
  const modes = JSON.parse(readFileSync(join(dir, "modes.json"), "utf8")) as Record<string, { balanceOverrides?: Record<string, unknown> }>;
  for (const mode of Object.values(modes)) {
    const overrides = (mode.balanceOverrides ??= {});
    const structures = ((overrides.structures as Record<string, Record<string, unknown>> | undefined) ?? {});
    for (const kind of ["outer", "middle", "gate", "core"]) structures[kind] = { ...(structures[kind] ?? {}), integrity: 60 };
    overrides.structures = structures;
  }
  writeFileSync(join(dir, "modes.json"), JSON.stringify(modes, null, 2));
  return dir;
}

const HANDS: Record<string, (random: () => number) => (frame: Frame, index: number) => PlayerIntent[]> = { skirmish, victory };

/** One value hash per part of the frame, so that a difference names its part before anybody reads a frame. */
function hashes(frame: Record<string, unknown>): Record<string, string> {
  const parts: Record<string, string> = {};
  const clock: Record<string, unknown> = {};
  for (const [k, v] of Object.entries(frame)) {
    if (v !== null && typeof v === "object") parts[k] = valueHash(v);
    else clock[k] = v;
  }
  parts.clock = valueHash(clock);
  return parts;
}

const wireLines: string[] = [JSON.stringify({ wire: 1, scenario, seed, frameSeconds: FRAME })];

async function record(): Promise<{ tape: string; frames: string; wire: string }> {
  const clock = new ManualClock();
  const contentDir = scenario === "victory" ? victoryContent() : undefined;
  const server = await startServer({ port: 0, log: () => undefined, clock, seed, loading: { countdownMs: 3000 }, limits: { messagesPerSecond: 1e9, messageBurst: 1e9 }, ...(contentDir ? { contentDir } : {}) });
  const wire = new Wire();
  const client = new HeadlessClient({ serverUrl: server.wsUrl, transport: wire, store: new MemoryStore() });
  const hand = (HANDS[scenario] ?? skirmish)(rng(seed));
  const lines: string[] = [JSON.stringify({ tape: 1, scenario, seed, seconds, frameSeconds: FRAME, lagMs: LAG_MS })];
  const full: string[] = [];
  let intents: PlayerIntent[] = [];
  const total = Math.round(seconds / FRAME);
  const screens = new Map<string, number>();
  let resultSeen = false;
  let afterResult = 0;
  let ending = "";
  for (let i = 0; i < total; i++) {
    // The server's side of this frame: what the client sent arrives, the clock moves, the answers are collected.
    await wire.flush();
    clock.advance(FRAME * 1000);
    wire.now = clock.now();
    await wire.flush();
    // The client's side.
    const rx: TransportEvent[] = [];
    const poll = wire.poll.bind(wire);
    wire.poll = () => {
      const events = poll();
      rx.push(...events);
      return events;
    };
    for (const intent of intents) client.send(intent);
    const frame = client.advance(FRAME) as Frame;
    wire.poll = poll;
    const tx = client.takeSent();
    lines.push(JSON.stringify({ f: i, in: intents, rx, tx, h: hashes(frame) }));
    // The socket's traffic alone, small enough for a test to read without unpacking: the frames in which
    // something arrived or was sent, a view cut down to its envelope (native/tests/client/connection.test.cpp).
    if (rx.length > 0 || tx.length > 0) {
      const cut = rx.map((ev) => {
        if (ev.kind !== "message") return ev;
        const msg = JSON.parse(ev.text) as { t: string; key?: boolean };
        return msg.t === "view" ? { kind: "message", text: JSON.stringify({ t: "view", key: msg.key }) } : ev;
      });
      wireLines.push(JSON.stringify({ f: i, rx: cut, tx }));
    }
    if (dumpEvery > 0 && i % dumpEvery === 0) full.push(JSON.stringify({ f: i, frame }));
    if (explain && i === explain.f) explained = frame;
    intents = hand(frame, i);
    // A scenario that ends by itself: two seconds after the result was left, the tape is over.
    screens.set(frame.screen, (screens.get(frame.screen) ?? 0) + 1);
    if (frame.screen === "Result" && !resultSeen) {
      resultSeen = true;
      const hud = frame.hud as { result?: { model?: { title?: string } } } | undefined;
      ending = `result "${hud?.result?.model?.title ?? "?"}" at frame ${i}`;
    }
    if (resultSeen && frame.screen === "Home" && ++afterResult >= 120) break;
  }
  console.error(`${scenario}: ${[...screens].map(([k, n]) => `${k} ${n}`).join(", ")}${ending ? `; ${ending}` : ""}`);
  wire.close();
  await server.close();
  if (contentDir) rmSync(contentDir, { recursive: true, force: true });
  return { tape: lines.join("\n") + "\n", frames: full.join("\n") + (full.length ? "\n" : ""), wire: wireLines.join("\n") + "\n" };
}

const result = await record();
if (explain) {
  const frame = explained ?? {};
  const parts: Record<string, unknown> = {};
  const clock: Record<string, unknown> = {};
  for (const [k, v] of Object.entries(frame)) {
    if (v !== null && typeof v === "object") parts[k] = v;
    else clock[k] = v;
  }
  parts.clock = clock;
  // The reference's frame beside the failed one, for reading the two side by side.
  writeFileSync(arg("explain", "").replace(/\.json$/, ".reference.json"), JSON.stringify({ f: explain.f, frame: parts }));
  let differing = 0;
  for (const part of new Set([...Object.keys(parts), ...Object.keys(explain.frame)])) {
    if (valueHash(parts[part]) === valueHash(explain.frame[part])) continue;
    differing++;
    const d = firstDifference(JSON.parse(JSON.stringify(parts[part] ?? null)), explain.frame[part] ?? null, part);
    console.log(`${part}: ${d ? `${d.path}: expected ${JSON.stringify(d.expected)?.slice(0, 300)}, got ${JSON.stringify(d.actual)?.slice(0, 300)}` : "differs only in what a hash sees (a number's bits)"}`);
  }
  console.log(`frame ${explain.f}: ${differing} parts differ`);
  process.exit(differing ? 3 : 0);
}
if (check) {
  const disk = out.endsWith(".xz") ? spawnSync("xz", ["-dc", out], { encoding: "utf8", maxBuffer: 1 << 28 }).stdout : readFileSync(out, "utf8");
  if (disk === result.tape) {
    console.log(`identical: ${out}`);
    process.exit(0);
  }
  const a = disk.split("\n");
  const b = result.tape.split("\n");
  const at = a.findIndex((line, i) => line !== b[i]);
  console.log(`DIFFERENT from line ${at + 1} of ${out}`);
  process.exit(1);
}
mkdirSync(dirname(out), { recursive: true });
if (out.endsWith(".xz")) writeFileSync(out, spawnSync("xz", ["-9", "-c"], { input: result.tape, maxBuffer: 1 << 28 }).stdout);
else writeFileSync(out, result.tape);
// The extract a test reads goes beside the tests, and only for the committed tape (a recording made to try something must not replace it).
if (!args.includes("--out")) {
  mkdirSync(join("native", "tests", "client", "tapes"), { recursive: true });
  writeFileSync(join("native", "tests", "client", "tapes", `${scenario}.wire.jsonl`), result.wire);
  // The tape itself, unpacked, for native/tests/client/tape.test.cpp (not committed: it is this file's packed tape).
  writeFileSync(join("native", "tests", "client", "tapes", `${scenario}.tape.jsonl`), result.tape);
}
if (dumpEvery > 0) writeFileSync(out.replace(/\.tape\.jsonl(\.xz)?$/, ".frames.jsonl"), result.frames);
console.log(`${out}: ${result.tape.split("\n").length - 2} frames, ${(result.tape.length / 1e6).toFixed(1)} MB`);
process.exit(0);
