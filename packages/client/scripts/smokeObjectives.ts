// The smoke run's objectives phase (SMOKE_ONLY=objectives): the neutral objectives of M5 in the running game, with
// stills, a video and checks of what the client draws. It plays on a copy of the content with a fast test balance
// (fastObjectiveBalance: the Relay opens and the Wrecker stands within the first minutes, a weaker Wrecker), against
// the Augment bots, with real input for everything the own Operative does (moves by right clicks on the minimap,
// attacks by right clicks on the unit).
//
// Staged, through the server's test hook at a window boundary (Stage): the pickups. They are created with the core's
// own `dropPickup` (a camp's fresh drop, a dropped buff with its clock running, ESCORT at the Operative's feet);
// collecting them, and everything that follows, is the core's rules. If the Wrecker still stands when its deadline
// is over, the killing blow is staged too (the core's `applyDamage`, by the own Operative) and the report says so.
//
// Every situation waits for its condition with a clear deadline. One that does not come (the bots took the Relay
// first, the Operative went offline on the way) is reported as "Situation nicht eingetreten" with what was there
// instead; it is neither a failure of the run nor skipped in silence. Failures are what the client got wrong while
// the situation was there (a pickup in the view without its label, a held Relay without its HUD line, ...).
import { spawnSync } from "node:child_process";
import { join } from "node:path";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { applyDamage, dropPickup, getEntity } from "@cyberlane/sim";
import type { WorldPage } from "./smokeWorld.ts";

const sleep = (ms: number): Promise<void> => new Promise((r) => setTimeout(r, ms));

/** The test balance of this phase (a patch over content/balance.json; the rules are the core's). */
export function fastObjectiveBalance(bal: Record<string, unknown>): Record<string, unknown> {
  const o = bal.objectives as { relay: Record<string, unknown>; wrecker: Record<string, unknown> & { neutral: Record<string, unknown> & { attack: Record<string, unknown> }; mech: Record<string, unknown> } };
  o.relay.firstSeconds = 70;
  o.relay.captureSeconds = 6;
  o.relay.lockSeconds = 25;
  o.wrecker.firstSpawnSeconds = 140;
  o.wrecker.respawnSeconds = 90;
  o.wrecker.neutral.integrity = 1100;
  o.wrecker.neutral.attack.damage = 15;
  o.wrecker.mech.moveSpeed = 4.5;
  return { relay: { firstSeconds: 70, captureSeconds: 6, lockSeconds: 25 }, wrecker: { firstSpawnSeconds: 140, respawnSeconds: 90, neutralIntegrity: 1100, neutralDamage: 15, mechMoveSpeed: 4.5 } };
}

interface StageMatch {
  ctx: MatchContext;
  world: World;
}

/** Work for the server's tick loop: run at the next window boundary of the match (the server's test hook). */
export class Stage {
  private queue: { fn: (m: StageMatch) => unknown; resolve: (v: unknown) => void; reject: (e: unknown) => void }[] = [];
  private readonly standing = new Set<(m: StageMatch) => void>();
  readonly log: string[] = [];

  readonly hook = (_room: unknown, match: StageMatch): void => {
    for (const fn of this.standing) fn(match);
    if (this.queue.length === 0) return;
    for (const job of this.queue.splice(0)) {
      try {
        job.resolve(job.fn(match));
      } catch (err) {
        job.reject(err);
      }
    }
  };

  /** Work for every window boundary until the returned function is called. */
  every(what: string, fn: (m: StageMatch) => void): () => void {
    this.log.push(`from now on: ${what}`);
    this.standing.add(fn);
    return () => {
      if (this.standing.delete(fn)) this.log.push(`no longer: ${what}`);
    };
  }

  run<T>(what: string, fn: (m: StageMatch) => T): Promise<T> {
    this.log.push(what);
    return new Promise<T>((resolve, reject) => {
      const t = setTimeout(() => reject(new Error(`stage: no window boundary within 10 s for "${what}"`)), 10000);
      this.queue.push({
        fn,
        resolve: (v) => {
          clearTimeout(t);
          resolve(v as T);
        },
        reject: (e) => {
          clearTimeout(t);
          reject(e);
        },
      });
    });
  }
}

export interface ObjectivesPhaseContext {
  page: WorldPage & { waitFor(expression: string, ms: number, what: string): Promise<void> };
  shotsDir: string;
  tag: string;
  report: Record<string, unknown>;
  failures: string[];
  stage: Stage;
  recordVideo(name: string, ms: number, tick: () => Promise<void>): Promise<Record<string, unknown>>;
}

interface Pt {
  x: number;
  y: number;
}
interface Screen {
  sx: number;
  sy: number;
  onScreen: boolean;
}
interface Buff {
  name: string;
  ticksLeft: number;
}
interface Od {
  tick: number;
  renderTick: number;
  team: "A" | "B";
  self: { id: number; x: number; y: number; alive: boolean; inCover: boolean; buffs: Buff[]; integrity: number; order: string; targetId: number | null } | null;
  drawn: { pickups: number; dropped: number; relay: string; wrecker: string; mechs: number; labels: Record<string, string> };
  hud: { buffs: string[]; relay: string };
  bar: { on: boolean; text: string };
  fog: { relayOpen: boolean; sources: number };
  announced: { tick: number; text: string; team: string | null }[];
  sensors: ({ id: number; team: string; holderId: number | null; detects: boolean; drawn: boolean } & Pt & Screen)[];
  pickups: ({ id: number; buff: string; dropped: boolean; gives: number; expiresIn: number } & Pt & Screen)[];
  mechs: ({ id: number; team: string; lane: string | null; integrity: number; drawn: string | null } & Pt & Screen)[];
  wrecker: ({ up: boolean; visible: boolean; entityId: number; respawnTick: number | null; lastTakenBy: string | null; lane: string | null; seen: ({ integrity: number; maxIntegrity: number; targetId: number | null } & Pt) | null } & Pt & Screen) | null;
  relay: ({ up: boolean; owner: string | null; lockedUntil: number | null; capturing: string | null; progress: number | null; opensAt: number | null } & Pt & Screen) | null;
  biteSources: number[];
  structures: { id: number; mapId: string; team: string; kind: string; x: number; y: number; status: string }[];
}

type Outcome = { status: "ok" | "Situation nicht eingetreten" | "error"; detail: string; shots: string[]; staged?: string[]; atTick?: number };

export async function objectivesPhase(ctx: ObjectivesPhaseContext): Promise<void> {
  const { page, report, failures, stage } = ctx;
  const g = "window.__cyber.game()";
  const situations: Record<string, Outcome> = {};
  report.objectives = situations;
  const od = (): Promise<Od> => page.eval<Od>(`JSON.parse(JSON.stringify(${g}.objectivesDebug()))`);
  const cam = (x: number | null, y: number, d: number | null = null, glide = false): Promise<unknown> => page.eval(`${g}.debugCamera(${x === null ? "null" : x}, ${y}, ${d === null ? "null" : d}, ${glide})`);
  const fail = (what: string): void => {
    failures.push(`objectives: ${what}`);
  };
  const map = await page.eval<{ width: number; height: number; team: "A" | "B"; base: { x: number; y: number }; cover: { x: number; y: number; w: number; h: number }[]; relay: Pt; pit: Pt; seat: number }>(
    `(() => { const m = ${g}.match; const base = m.map.bases.find((b) => b.team === m.team); const o = (t) => m.map.objectives.find((x) => x.type === t); return { width: m.map.width, height: m.map.height, team: m.team, base: { x: base.x, y: base.y }, cover: m.map.cover, relay: { x: o("relay").x, y: o("relay").y }, pit: { x: o("wrecker").x, y: o("wrecker").y }, seat: m.seat }; })()`,
  );
  const mine = map.team;
  // Places on the own side: mirrored for team B (District is mirrored about x = 120).
  const side = (x: number): number => (mine === "A" ? x : map.width - x);
  report.objectivesTeam = mine;

  /** A right click on the minimap: the move order of a player who points at the map (real input). */
  const minimapMove = async (p: Pt): Promise<void> => {
    const r = await page.eval<{ left: number; top: number; width: number; height: number }>("(() => { const b = document.querySelector('.minimap').getBoundingClientRect(); return { left: b.left, top: b.top, width: b.width, height: b.height }; })()");
    await page.click(r.left + (p.x / map.width) * r.width, r.top + (p.y / map.height) * r.height, "right");
  };
  /**
   * Walks there by minimap clicks (a pixel of the minimap is about a metre); true once within `within` metres or
   * once `done` holds, false at the deadline.
   */
  const walkTo = async (p: Pt, within: number, ms: number, done?: (d: Od) => boolean): Promise<boolean> => {
    const until = Date.now() + ms;
    let last = 0;
    while (Date.now() < until) {
      const d = await od();
      if (d.self && d.self.alive && (Math.hypot(d.self.x - p.x, d.self.y - p.y) <= within || (done !== undefined && done(d)))) return true;
      if (Date.now() - last > 3000 && d.self?.alive) {
        await minimapMove(p);
        last = Date.now();
      }
      await sleep(300);
    }
    return false;
  };
  /** Waits for a condition on the client's objective state; the last state either way. */
  const waitFor = async (pred: (d: Od) => boolean, ms: number, each?: (d: Od) => Promise<void>): Promise<{ ok: boolean; d: Od }> => {
    const until = Date.now() + ms;
    let d = await od();
    while (Date.now() < until) {
      if (pred(d)) return { ok: true, d };
      if (each) await each(d);
      await sleep(250);
      d = await od();
    }
    return { ok: pred(d), d };
  };
  const shot = async (name: string): Promise<string> => page.shot(name);
  const selfEntity = (m: StageMatch): Entity => getEntity(m.world, m.world.players[map.seat].entityId) as Entity;
  /** A right click on a unit on screen: the hover must see it first (one frame), then the click attacks. */
  const attackOnScreen = async (s: Screen): Promise<void> => {
    await page.mouse("mouseMoved", s.sx, s.sy);
    await sleep(220);
    await page.click(s.sx, s.sy, "right");
    // The cursor leaves the unit (its red hover ring would stand in every still), away from the screen's edges.
    await sleep(120);
    await page.mouse("mouseMoved", 330, 420);
  };
  const note = (name: string, o: Outcome): void => {
    situations[name] = o;
    console.log(`objectives: ${name}: ${o.status}${o.detail ? ` (${o.detail})` : ""}`);
  };
  const describe = (d: Od): string =>
    `relay ${d.relay ? `${d.relay.owner ?? "N"} up=${d.relay.up} lock=${d.relay.lockedUntil !== null} capturing=${d.relay.capturing}` : "-"}, wrecker ${d.drawn.wrecker || "-"}, self ${d.self ? `${d.self.alive ? "alive" : "offline"} at (${d.self.x.toFixed(1)}, ${d.self.y.toFixed(1)}) buffs ${d.self.buffs.map((b) => b.name).join("+") || "none"}` : "-"}, tick ${d.tick}`;

  // The kit map first (stills of the world, not the graybox).
  await page.waitFor(`${g}.worldDebug().kit !== null`, 60000, "the kit map").catch(() => fail("the kit map was not built within 60 s"));

  // ---- 1. Pickups on the ground: a camp's fresh BITE and a dropped OVERCLOCK in front of the own spawn, once the
  // allied bots have left the base (a bot takes a pickup within 14 m, a jungler within 34 m: the first run lost both
  // to the allied jungler while the own Operative walked there).
  const P1 = { x: side(map.base.x + 9), y: map.base.y - 1.6 };
  const P2 = { x: side(map.base.x + 9), y: map.base.y + 1.6 };
  {
    const allies = async (): Promise<number> =>
      page.eval<number>(`(() => { const d = ${g}.debug(); const me = ${g}.objectivesDebug().self; return d.entities.filter((e) => e.kind === "operative" && e.team === ${JSON.stringify(mine)} && (!me || e.id !== me.id) && Math.hypot(e.x - ${P1.x}, e.y - ${map.base.y}) < 38).length; })()`);
    const leftAt = Date.now();
    while (Date.now() - leftAt < 40000 && (await allies()) > 0) await sleep(500);
    report.alliesLeftBaseAfterMs = Date.now() - leftAt;
    const staged = await stage.run("pickups: a fresh BITE and a dropped OVERCLOCK in the own base", (m) => {
      dropPickup(m.ctx, m.world, "BITE", P1.x, P1.y, 0, -1);
      dropPickup(m.ctx, m.world, "OVERCLOCK", P2.x, P2.y, m.world.tick + 50 * 30, mine === "A" ? 0 : 1);
      return m.world.tick;
    });
    const r = await waitFor((d) => d.pickups.length >= 2 && Object.keys(d.drawn.labels).filter((k) => k.startsWith("pickup:")).length >= 2, 8000, async () => {
      await cam(side(map.base.x + 7), map.base.y, null);
    });
    await cam(side(map.base.x + 7), map.base.y, null);
    await sleep(1800);
    const d = await od();
    const shots = [await shot("60-pickups-ground.png")];
    const labels = Object.values(d.drawn.labels).filter((t) => /BITE|OVERCLOCK/.test(t));
    if (!r.ok) note("pickup on the ground", { status: "Situation nicht eingetreten", detail: `staged at tick ${staged}, client shows ${d.pickups.length} pickups: ${describe(d)}`, shots, staged: ["dropPickup BITE (fresh)", "dropPickup OVERCLOCK (dropped)"] });
    else {
      note("pickup on the ground", { status: "ok", detail: `labels ${JSON.stringify(labels)}; dropped drawn ${d.drawn.dropped}`, shots, staged: ["dropPickup BITE (fresh)", "dropPickup OVERCLOCK (dropped, 50 s left)"], atTick: d.tick });
      if (!labels.some((t) => /BITE 2:00/.test(t))) fail(`the fresh BITE pickup has no label with the 2:00 it gives: ${JSON.stringify(labels)}`);
      if (!labels.some((t) => /OVERCLOCK/.test(t) && /DROPPED/.test(t))) fail(`the dropped OVERCLOCK is not marked as dropped: ${JSON.stringify(labels)}`);
      if (d.drawn.dropped !== 1) fail(`dropped pickups drawn: ${d.drawn.dropped}`);
    }
  }

  // ---- 2. A figure with two buffs: the own Operative walks over both (if somebody else took them, the two are
  // staged again at its feet).
  {
    await walkTo(P1, 0.6, 15000);
    await walkTo(P2, 0.6, 15000);
    let r = await waitFor((d) => (d.self?.buffs.length ?? 0) >= 2, 4000);
    if (!r.ok) {
      await stage.run("pickups: BITE and OVERCLOCK again at the own Operative's feet (the first two were taken by others)", (m) => {
        const e = selfEntity(m);
        if (!e.alive) return false;
        dropPickup(m.ctx, m.world, "BITE", e.x, e.y, 0, -1);
        dropPickup(m.ctx, m.world, "OVERCLOCK", e.x, e.y, 0, -1);
        return true;
      });
      r = await waitFor((d) => (d.self?.buffs.length ?? 0) >= 2, 6000);
    }
    await cam(r.d.self ? r.d.self.x : side(map.base.x + 9), r.d.self ? r.d.self.y : map.base.y, null);
    await sleep(1200);
    const d = await od();
    const shots = [await shot("61-two-buffs.png")];
    if (!r.ok) note("figure with two buffs", { status: "Situation nicht eingetreten", detail: describe(d), shots });
    else {
      note("figure with two buffs", { status: "ok", detail: `HUD ${JSON.stringify(d.hud.buffs)}, bar ${d.bar.text}`, shots, atTick: d.tick });
      const badges = await page.eval<number>("document.querySelectorAll('.sm-buff').length - [...document.querySelectorAll('.sm-buff')].filter((e) => e.style.display === 'none' || e.parentElement.style.display === 'none').length");
      if (badges < 2) fail(`buff badges over the bar: ${badges}`);
      if (d.hud.buffs.length < 2 || !d.hud.buffs.every((t) => /\d:\d\d/.test(t))) fail(`HUD buff chips: ${JSON.stringify(d.hud.buffs)}`);
      if (d.self?.buffs.some((b) => b.name === "OVERCLOCK") && !d.bar.on) fail("OVERCLOCK held but the bar does not show it");
      if (d.self?.buffs.some((b) => b.name === "BITE") && !d.biteSources.includes(d.self.id)) fail("BITE held but the own shots are not marked as burning");
    }
  }

  // ---- 3. ESCORT: picked up where the Operative stands; its Sensors follow it into a cover patch.
  {
    await stage.run("pickup: ESCORT at the own Operative's feet", (m) => {
      const e = selfEntity(m);
      if (e.alive) dropPickup(m.ctx, m.world, "ESCORT", e.x, e.y, 0, -1);
      return e.alive;
    });
    const got = await waitFor((d) => (d.self?.buffs.some((b) => b.name === "ESCORT") ?? false) && d.sensors.filter((s) => s.team === mine).length === 2, 8000);
    // The nearest cover patch on the way to the Relay: on the own side of the top lane.
    const cover = map.cover.filter((c) => (mine === "A" ? c.x < 120 : c.x > 120)).sort((a, b) => Math.hypot(a.x - side(60), a.y - 40) - Math.hypot(b.x - side(60), b.y - 40))[0];
    const inside = await walkTo({ x: cover.x, y: cover.y }, 1.2, 40000, (d) => d.self?.inCover === true);
    const r = await waitFor((d) => d.self?.inCover === true && d.sensors.filter((s) => s.team === mine).length === 2, 8000);
    await sleep(1500);
    const d = await od();
    if (d.self) await cam(d.self.x, d.self.y, null);
    await sleep(900);
    const shots = [await shot("62-escort-in-cover.png")];
    if (!got.ok || !inside || !r.ok) note("ESCORT holder with Sensors in cover", { status: "Situation nicht eingetreten", detail: `escort ${got.ok}, reached cover ${inside}, in cover ${d.self?.inCover}: ${describe(d)}`, shots, staged: ["dropPickup ESCORT at the Operative"] });
    else {
      const own = d.sensors.filter((s) => s.team === mine);
      note("ESCORT holder with Sensors in cover", { status: "ok", detail: `cover patch at (${cover.x}, ${cover.y}); Sensors ${own.map((s) => `(${s.x.toFixed(1)}, ${s.y.toFixed(1)}) drawn=${s.drawn} detects=${s.detects}`).join(", ")}`, shots, staged: ["dropPickup ESCORT at the Operative"], atTick: d.tick });
      if (!own.every((s) => s.drawn)) fail("an own Sensor in the view is not drawn");
      if (!own.every((s) => s.detects && s.holderId === d.self?.id)) fail(`own Sensors: ${JSON.stringify(own)}`);
    }
  }

  // ---- 4. The Relay: neutral, being captured (with the video), held and locked, held.
  {
    const wait = { x: map.relay.x - (mine === "A" ? 9 : -9), y: map.relay.y };
    const near = await walkTo(wait, 1.5, 45000);
    let d = await od();
    await cam(map.relay.x, map.relay.y + 2, null);
    await sleep(800);
    const closedShot = d.relay && !d.relay.up ? await shot("63-relay-closed.png") : null;
    // Neutral: open and nobody holds it.
    const open = await waitFor((x) => x.relay !== null && x.relay.up, 75000, async () => {
      await cam(map.relay.x, map.relay.y + 2, null);
    });
    d = open.d;
    await sleep(400);
    d = await od();
    if (open.ok && d.relay && d.relay.owner === null && d.relay.capturing === null) {
      const shots = [await shot("63-relay-neutral.png"), ...(closedShot ? [closedShot] : [])];
      note("Relay neutral", { status: "ok", detail: `reached the waiting point ${near}; ${d.drawn.relay}; label ${d.drawn.labels.relay ?? ""}`, shots, atTick: d.tick });
    } else note("Relay neutral", { status: "Situation nicht eingetreten", detail: `open ${open.ok}: ${describe(d)}`, shots: closedShot ? [closedShot] : [] });

    // Capturing, recorded: the Operative steps into the circle; a still at about half the capture.
    let capturingShot: string | null = null;
    let capturingDetail = "";
    let stepped = false;
    const video = await ctx.recordVideo("72-relay-capture.mp4", 15000, async () => {
      const x = await od();
      if (!stepped) {
        stepped = true;
        await minimapMove({ x: map.relay.x - (mine === "A" ? 2.5 : -2.5), y: map.relay.y });
      }
      await cam(map.relay.x, map.relay.y + 2, null, true);
      if (!capturingShot && x.relay && x.relay.capturing !== null && (x.relay.progress ?? 0) >= 0.3 && (x.relay.progress ?? 0) <= 0.85) {
        capturingShot = await shot("64-relay-capturing.png");
        capturingDetail = `${x.drawn.relay}; label ${x.drawn.labels.relay ?? ""}`;
      }
    });
    report.relayVideo = video;
    if (capturingShot) note("Relay being captured", { status: "ok", detail: capturingDetail, shots: [capturingShot, String(video.file ?? "")] });
    else {
      d = await od();
      note("Relay being captured", { status: "Situation nicht eingetreten", detail: `no capture between 30 and 85 % seen while recording: ${describe(d)}`, shots: [String(video.file ?? "")] });
    }
    // Held and locked.
    const held = await waitFor((x) => x.relay !== null && x.relay.owner !== null && x.relay.lockedUntil !== null && x.relay.lockedUntil > x.tick, 30000);
    d = held.d;
    await cam(map.relay.x, map.relay.y + 2, null);
    await sleep(700);
    d = await od();
    if (held.ok) {
      const shots = [await shot("65-relay-held-locked.png")];
      note("Relay held and locked", { status: "ok", detail: `${d.drawn.relay}; HUD "${d.hud.relay}"; fog open ${d.fog.relayOpen}; said ${JSON.stringify(d.announced.map((a) => a.text))}`, shots, atTick: d.tick });
      if (!d.announced.some((a) => /Relay/.test(a.text))) fail("the Relay changed hands without an announcement");
      if (!d.hud.relay) fail("a held Relay without the HUD line");
      if (d.relay?.owner === mine && !d.fog.relayOpen) fail("the own team holds the Relay but the fog is not open over the trench");
      if (d.relay?.owner !== mine && d.fog.relayOpen) fail("the fog is open over the trench though the enemy holds the Relay");
    } else note("Relay held and locked", { status: "Situation nicht eingetreten", detail: describe(d), shots: [] });
    // Held, the lock over (the lock of this balance is 25 s).
    const free = await waitFor((x) => x.relay !== null && x.relay.owner !== null && x.relay.lockedUntil === null, 45000, async () => {
      await cam(map.relay.x, map.relay.y + 2, null);
    });
    d = free.d;
    if (free.ok) {
      await sleep(300);
      d = await od();
      note("Relay held", { status: "ok", detail: `${d.drawn.relay}; label ${d.drawn.labels.relay ?? ""}`, shots: [await shot("66-relay-held.png")], atTick: d.tick });
    } else note("Relay held", { status: "Situation nicht eingetreten", detail: describe(d), shots: [] });
  }

  // ---- 5. The Wrecker: it stands, the own Operative fights it (still and video), the take, the empty pit.
  {
    const edge = { x: map.pit.x, y: map.pit.y - 8 };
    await walkTo(edge, 2, 45000);
    const up = await waitFor((x) => x.wrecker !== null && x.wrecker.up, 120000, async () => {
      await cam(map.pit.x, map.pit.y, null);
    });
    let d = up.d;
    if (!up.ok) note("Wrecker in a fight", { status: "Situation nicht eingetreten", detail: `the Wrecker did not stand within 120 s: ${describe(d)}`, shots: [] });
    else {
      // BITE for the fight (the one from the base has run out by now): its burn shows on the own shots.
      await stage.run("pickup: a fresh BITE at the own Operative's feet before the fight", (m) => {
        const e = selfEntity(m);
        if (e.alive) dropPickup(m.ctx, m.world, "BITE", e.x, e.y, 0, -1);
        return e.alive;
      });
      await cam(map.pit.x, map.pit.y - 1, null);
      await sleep(1200);
      const fighting = await waitFor(
        (x) => x.wrecker !== null && x.wrecker.seen !== null && x.wrecker.seen.targetId !== null && x.self !== null && x.self.targetId === x.wrecker.entityId,
        20000,
        async (x) => {
          if (x.wrecker?.onScreen && x.self?.alive && x.self.targetId !== x.wrecker.entityId) await attackOnScreen(x.wrecker);
        },
      );
      d = fighting.d;
      // The frame between the Operative and the machine.
      const frame = async (x: Od): Promise<void> => {
        if (x.self && x.wrecker?.seen) await cam((x.self.x + x.wrecker.seen.x) / 2, (x.self.y + x.wrecker.seen.y) / 2 + 1, null, true);
      };
      if (fighting.ok) {
        await frame(d);
        await sleep(2500);
        d = await od();
        await frame(d);
        await sleep(600);
        const still = await shot("67-wrecker-fight.png");
        note("Wrecker in a fight", { status: "ok", detail: `${d.drawn.wrecker}; Wrecker targets the own Operative ${d.wrecker?.seen?.targetId === d.self?.id}; BITE on the own shots ${d.biteSources.includes(d.self?.id ?? -1)}`, shots: [still], atTick: d.tick });
        const video = await ctx.recordVideo("73-wrecker-fight.mp4", 14000, async () => {
          const x = await od();
          await frame(x);
          if (x.wrecker?.up && x.wrecker.onScreen && x.self?.alive && x.self.targetId !== x.wrecker.entityId) await attackOnScreen(x.wrecker);
        });
        report.wreckerVideo = video;
        situations["Wrecker in a fight"].shots.push(String(video.file ?? ""));
      } else note("Wrecker in a fight", { status: "Situation nicht eingetreten", detail: `no fight within 20 s: ${describe(d)}`, shots: [await shot("67-wrecker-no-fight.png")] });
      // The take: by the own fire, else staged after 40 s.
      let taken = await waitFor((x) => x.wrecker !== null && !x.wrecker.up, 40000, async (x) => {
        if (x.wrecker?.up && x.wrecker.onScreen && x.self?.alive && x.self.targetId !== x.wrecker.entityId) await attackOnScreen(x.wrecker);
      });
      let stagedTake = false;
      if (!taken.ok) {
        const done = await stage.run("the Wrecker's killing blow by the own Operative (it still stood after 40 s)", (m) => {
          const w = getEntity(m.world, m.world.wrecker.entityId) as Entity;
          const me = selfEntity(m);
          if (!w.alive || !me.alive) return false;
          applyDamage(m.ctx, m.world, w, { targetId: w.id, amount: w.hp + 1000, type: "kinetic", sourceKind: "basicAttack", attackerId: me.id, attackerTeam: me.team, attackerSeat: me.seat, programId: null, tick: m.world.tick });
          return true;
        });
        stagedTake = done;
        taken = await waitFor((x) => x.wrecker !== null && !x.wrecker.up, 5000);
      }
      d = taken.d;
      await cam(map.pit.x, map.pit.y, null);
      await sleep(1500);
      d = await od();
      if (taken.ok) {
        const said = d.announced.filter((a) => /Wrecker/.test(a.text)).map((a) => a.text);
        note("Wrecker taken, pit empty", { status: "ok", detail: `by ${d.wrecker?.lastTakenBy} to ${d.wrecker?.lane}; ${d.drawn.wrecker}; pit label ${d.drawn.labels.pit ?? ""}; said ${JSON.stringify(said)}`, shots: [await shot("69-wrecker-taken.png")], staged: stagedTake ? ["applyDamage: the killing blow by the own Operative"] : [], atTick: d.tick });
        if (!said.some((t) => /took the Wrecker/.test(t))) fail(`the take was not announced: ${JSON.stringify(said)}`);
        if (!said.some((t) => /stands in its pit/.test(t))) fail(`the Wrecker standing up was not announced: ${JSON.stringify(said)}`);
        if (!d.drawn.labels.pit) fail("the empty pit shows no countdown");
      } else note("Wrecker taken, pit empty", { status: "Situation nicht eingetreten", detail: describe(d), shots: [] });
      // Out of the pit, back towards the own side: an offline Operative's death recap would cover the next stills.
      await minimapMove({ x: side(map.pit.x - 22), y: map.pit.y + 18 });
    }
  }

  // ---- 6. The mech on its lane, at an enemy Node.
  {
    const appear = await waitFor((x) => x.mechs.length > 0, 12000);
    let d = appear.d;
    if (!appear.ok) note("mech at a Node", { status: "Situation nicht eingetreten", detail: `no mech in the view: ${describe(d)}`, shots: [] });
    else {
      // A still of the mech on its way, in any case (it may fall before it reaches a Node).
      const walking = await waitFor((x) => x.mechs.length === 0 || Math.hypot(x.mechs[0].x - map.pit.x, x.mechs[0].y - map.pit.y) > 16, 20000, async (x) => {
        if (x.mechs[0]) await cam(x.mechs[0].x, x.mechs[0].y, null, true);
      });
      if (walking.d.mechs[0]) {
        // Framed a little south of it, so that the action bar does not cover it.
        await cam(walking.d.mechs[0].x, walking.d.mechs[0].y + 3, null);
        await sleep(900);
        const w = await od();
        if (w.mechs[0]) note("mech on its way", { status: "ok", detail: `mech of team ${w.mechs[0].team} on ${w.mechs[0].lane} at (${w.mechs[0].x.toFixed(1)}, ${w.mechs[0].y.toFixed(1)}), drawn as ${w.mechs[0].drawn}`, shots: [await shot("70-mech-on-lane.png")], atTick: w.tick });
      }
      const atNode = await waitFor(
        (x) =>
          x.mechs.some((m) => x.structures.some((s) => s.team !== m.team && s.status === "up" && (s.kind === "outer" || s.kind === "gate" || s.kind === "middle") && Math.hypot(s.x - m.x, s.y - m.y) < 13)),
        130000,
        async (x) => {
          const m = x.mechs[0];
          if (m) await cam(m.x, m.y, null, true);
        },
      );
      d = atNode.d;
      // An offline Operative's death recap covers the middle of the screen: wait a little for it to be back.
      if (d.self && !d.self.alive) d = (await waitFor((x) => x.self?.alive === true, 20000, async (x) => {
        if (x.mechs[0]) await cam(x.mechs[0].x, x.mechs[0].y, null, true);
      })).d;
      const m = d.mechs[0];
      if (m) await cam(m.x, m.y - 1, null);
      await sleep(1200);
      d = await od();
      if (atNode.ok && d.mechs[0]) {
        const mm = d.mechs[0];
        const node = d.structures.filter((s) => s.team !== mm.team && s.status === "up").sort((a, b) => Math.hypot(a.x - mm.x, a.y - mm.y) - Math.hypot(b.x - mm.x, b.y - mm.y))[0];
        note("mech at a Node", { status: "ok", detail: `mech of team ${mm.team} on ${mm.lane}, ${Math.round(mm.integrity)} Integrity, drawn as ${mm.drawn}, ${Math.hypot(node.x - mm.x, node.y - mm.y).toFixed(1)} m from ${node.mapId}`, shots: [await shot("70-mech-at-node.png")], atTick: d.tick });
        if (mm.drawn !== "mech") fail(`the mech is drawn as ${mm.drawn}`);
      } else note("mech at a Node", { status: "Situation nicht eingetreten", detail: `the mech did not reach an enemy Node within 130 s: ${describe(d)}`, shots: m ? [await shot("70-mech-on-lane.png")] : [] });
    }
  }

  // ---- 7. The minimap with every mark: Relay, Wrecker countdown, a pickup in sight, the mech.
  {
    // Where the team sees it: next to the own Operative, or (offline) next to the own outer Node of the bottom lane.
    const own = (await od()).structures.find((s) => s.team === mine && s.kind === "outer" && s.status === "up" && s.mapId.includes("bottom"));
    await stage.run("pickup: a fresh ESCORT where the own team sees it, for the minimap", (m) => {
      const e = selfEntity(m);
      // 7 m along the lane: on the minimap the own Operative's mark would cover a pickup at its feet (the first try,
      // 4 m across the lane, put it into the wall, where nobody sees it).
      if (e.alive) dropPickup(m.ctx, m.world, "ESCORT", e.x + (mine === "A" ? 7 : -7), e.y + 0.5, 0, -1);
      else if (own) dropPickup(m.ctx, m.world, "ESCORT", own.x + (mine === "A" ? 4 : -4), own.y - 2, 0, -1);
      return e.alive;
    });
    await sleep(1500);
    const d = await od();
    const marks = await page.eval<{ kind: string }[]>(`JSON.parse(JSON.stringify(${g}.minimapMarks()))`);
    const full = await shot("71-minimap-frame.png");
    const rect = await page.eval<{ left: number; top: number; width: number; height: number }>("(() => { const b = document.querySelector('.minimap').getBoundingClientRect(); return { left: Math.round(b.left), top: Math.round(b.top), width: Math.round(b.width), height: Math.round(b.height) }; })()");
    const src = join(ctx.shotsDir, full.split("/").pop() as string);
    const out = join(ctx.shotsDir, `${ctx.tag ? `${ctx.tag}-` : ""}71-minimap.png`);
    const ff = spawnSync("ffmpeg", ["-y", "-loglevel", "error", "-i", src, "-vf", `crop=${rect.width + 8}:${rect.height + 8}:${rect.left - 4}:${rect.top - 4},scale=iw*3:ih*3:flags=neighbor`, out], { encoding: "utf8" });
    if (ff.status !== 0) fail(`ffmpeg could not crop the minimap: ${ff.stderr}`);
    const kinds = [...new Set(marks.map((x) => x.kind))].sort();
    const want = ["mech", "pickup", "relay", "wrecker"];
    const missing = want.filter((k) => !kinds.includes(k));
    note("minimap with every mark", { status: missing.length === 0 ? "ok" : "Situation nicht eingetreten", detail: `marks ${JSON.stringify(marks)}${missing.length ? `; missing ${missing.join(", ")}: ${describe(d)}` : ""}`, shots: [`shots/${out.split("/").pop()}`, full], staged: ["dropPickup ESCORT next to the Operative"], atTick: d.tick });
  }

  report.objectivesStaged = stage.log.slice();
  const last = await od();
  report.objectivesAnnounced = last.announced;
}
