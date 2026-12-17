// Information over the real connection: two clients on different teams play a District match against and with
// bots. At every window boundary the test records, straight from the world, what each team sees. Every view a
// client rebuilds from its messages must contain exactly that and nothing more, and no message may carry a field
// outside the protocol.
//
// Since the M2/M3 merge the free seats are played by the Program bots, and both humans buy a Program through a
// quote and a bound commit and cast it at enemies, so that casts, shots, zones, statuses, charges and builds all
// travel. Besides the checks against the world, every rebuilt view must equal the core's own view of that seat at
// that boundary, field for field.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { PlayerView, ProgramDef, Snapshot } from "@cyberlane/protocol";
import { roundDeep, wireView } from "@cyberlane/protocol";
import type { Entity, ViewEvent, World } from "@cyberlane/sim";
import { buildPlayerView, getEntity, seenByTeam } from "@cyberlane/sim";
import type { LiveMatch } from "../src/index.ts";
import { startServer } from "../src/index.ts";
import { ManualClock } from "./clock.ts";
import type { TestClient } from "./helpers.ts";
import { connect } from "./helpers.ts";

const TICK_MS = 1000 / 30;

interface TruthEntity {
  x: number;
  y: number;
  hp: number;
  kind: string;
  /** Projectiles: the Program id the team may know (its owner is seen), else null. */
  program: string | null;
  /** Stack names on the unit that the team may know (the stack's owner is seen or on its own team). */
  stacks: Set<string>;
}

interface Truth {
  /** Per team: handle to the true state of every non-structure, non-zone entity that team sees right now. */
  sees: [Map<number, TruthEntity>, Map<number, TruthEntity>];
  /** Per team: handles of structures the team sees right now. */
  structures: [Set<number>, Set<number>];
  /** Per team: handle of every zone the team sees, with the Program id it may know. */
  zones: [Map<number, string | null>, Map<number, string | null>];
  /** Per seat: the events the core filtered for that seat's team plus its private ones. */
  events: ViewEvent[][];
  /** Per watched seat: the core's own view of that seat at this boundary, in wire form. */
  wire: Map<number, Snapshot>;
}

function ownerSeen(world: World, e: Entity, team: 0 | 1): boolean {
  const o = getEntity(world, e.srcId);
  return o !== undefined && !o.removed && seenByTeam(o, team);
}

function recordTruth(match: LiveMatch, watched: number[]): Truth {
  const world = match.world;
  const truth: Truth = { sees: [new Map(), new Map()], structures: [new Set(), new Set()], zones: [new Map(), new Map()], events: [], wire: new Map() };
  for (const team of [0, 1] as const) {
    for (const e of world.entities) {
      if (e.removed || !e.alive || !seenByTeam(e, team)) continue;
      const alias = e.alias[team];
      if (e.kind === "structure") {
        truth.structures[team].add(alias);
        continue;
      }
      if (e.kind === "zone") {
        const o = e.obj;
        truth.zones[team].set(alias, o !== null && ownerSeen(world, e, team) ? o.exec.prog.id : null);
        continue;
      }
      const stacks = new Set<string>();
      for (const s of world.statuses) {
        if (s.targetId !== e.id || s.kind !== "stack") continue;
        const owner = getEntity(world, s.exec.ownerId);
        if (s.exec.team === team || (owner !== undefined && seenByTeam(owner, team))) stacks.add(s.key.slice(s.key.lastIndexOf(":") + 1));
      }
      const program = e.kind === "projectile" && e.obj !== null && ownerSeen(world, e, team) ? e.obj.exec.prog.id : null;
      truth.sees[team].set(alias, { x: e.x, y: e.y, hp: e.hp, kind: e.kind, program, stacks });
    }
  }
  for (let seat = 0; seat < world.players.length; seat++) {
    const team = world.players[seat].team;
    const evs = world.teamEvents[team].concat(world.seatEvents[seat]).sort((a, b) => a.tick - b.tick);
    truth.events.push(roundDeep(evs));
  }
  for (const seat of watched) truth.wire.set(seat, wireView(buildPlayerView(match.ctx, world, seat)).snapshot);
  return truth;
}

// Every key that may appear anywhere in a server message. Anything else is a leak or a protocol change.
const ALLOWED_KEYS = new Set(
  (
    // M2
    "t v token name modes id maps teamSize windowTicks automation room code mode map state hostName isHost you seats seat team " +
    "slot human connected bot lane watching lastWinner match modeId mapId tickRate balance roster key s e tick window " +
    "timeSeconds winner players entities structures self kills deaths assists build augments credits lastHits alive " +
    "respawnTick entityId kind subtype x y radius integrity maxIntegrity targetId sourceId inert mapId attackRange status " +
    "vulnerable backOnlineTick visible add upd del type target attacker amount damageType sourceKind entity victimSeat " +
    "killerSeat assistSeats structure change wave buff implemented reason seq command n w q c detail attackDamage " +
    "attackCooldown attackReadyIn moveSpeed visionRange plating firewall inBase inCover canShop respawnIn order moving " +
    "cost weapon fireRate mobility " +
    // M3: Augments, the Program parts of builds and views, Program events
    "compute bandwidth energy programs buildPrice shield effects disabled rooted casting vx vy rangeLeft program zones " +
    "maxBandwidth maxEnergy revision value ticksLeft hostile charges maxCharges fill stage stageTicksLeft on follows " +
    // Balance round 3: what a field object stops (Walls, Enclosures, projectile barriers)
    "stopsMove stopsShots " +
    "absorbed caster windup aim ok price errors root proc borrowed sellLockedUntil " +
    // M2/M3 merge: bot style, published pricing, vision radii, own route, attack-move point, last-hit feedback
    "bots pricing vision route attackMove denied " +
    // M6: the Operative (figure) of every seat, in the room and the roster
    "figure " +
    // M7: whether a seat's player is known by an account, the kind of room, and (queue rooms) the tier
    "account kind ranked tier " +
    // M5: buffs on Operatives and pickups, sensors, and the public state of Relay and Wrecker
    "buffs expiresIn detects objectives up owner lockedUntilTick captureRadius capturingTeam captureProgress objective ticks " +
    // Full-body stats and refunds
    "regen bandwidthRegen energyRegen projectileSpeed integrityRegen refund chassis resilience " +
    // Protocol v5: attack passive events and weapon-charge state
    "attackCharge extraTargets targets " +
    // Protocol v6: six Turn 6 body stats on SelfView and BuildView.augments
    "critChance lifesteal kineticPen techPen healPower rechargeHaste critical source " +
    // 2026-11-23: own and allied Operatives concealed from the enemy (spec v3 section 7, concealment)
    "hidden " +
    // Protocol v9: the start of a match, who has loaded and the countdown (loading.ts)
    "loading phase ms progress ready " +
    // snapshot deltas: a patch of a list of records with ids (snapshot.ts)
    "$p"
  ).split(" "),
);
// Published content (map, balance, mode, pricing) and Program definitions (block trees, public by rule) are checked
// by shape elsewhere; their inner keys are not listed here.
const CONTENT_KEYS = new Set(["map", "balance", "mode", "pricing"]);

function checkKeys(value: unknown, path: string, out: string[]): void {
  if (Array.isArray(value)) {
    for (const v of value) checkKeys(v, path, out);
    return;
  }
  if (typeof value !== "object" || value === null) return;
  for (const [k, v] of Object.entries(value)) {
    // Delta lists of players and structures are [index, fields] pairs; plain arrays recurse above.
    if (!ALLOWED_KEYS.has(k)) out.push(`${path}.${k}`);
    if (path.endsWith("match") && CONTENT_KEYS.has(k)) continue;
    if (k === "root" && path.endsWith(".programs")) continue;
    checkKeys(v, `${path}.${k}`, out);
  }
}

function near(a: number, b: number): boolean {
  return Math.abs(a - b) <= 0.0051;
}

interface Seen {
  zones: number;
  enemyShots: number;
  enemyCasts: number;
  enemyCasting: number;
  statuses: number;
  ownCasts: number;
  enemyBuilds: number;
}

function checkView(view: PlayerView, team: 0 | 1, seat: number, truth: Truth, seen: Seen): void {
  const where = `seat ${seat} tick ${view.tick}`;
  const { events, ...state } = view;
  const wire = truth.wire.get(seat);
  assert.ok(wire, `${where}: the core's view was recorded`);
  assert.deepEqual(state, wire, `${where}: the rebuilt view is the core's view of this seat, field for field`);
  const sees = truth.sees[team];
  assert.equal(view.entities.length, sees.size, `${where}: exactly the entities the team sees`);
  for (const e of view.entities) {
    const t = sees.get(e.id);
    assert.ok(t, `${where}: entity ${e.id} is not seen by the team`);
    assert.ok(near(e.x, t.x) && near(e.y, t.y), `${where}: entity ${e.id} at the true position`);
    assert.ok(Math.abs(e.integrity - t.hp) <= 0.0051, `${where}: entity ${e.id} with its true Integrity`);
    const enemy = e.team !== view.team;
    if (e.kind === "operative" && enemy) assert.equal(e.targetId, null, `${where}: enemy intent is hidden`);
    if (enemy) assert.equal(e.vision, 0, `${where}: vision radii only of own units`);
    if (enemy) assert.equal(e.hidden, false, `${where}: concealment only of own units`);
    assert.equal(e.program, t.program, `${where}: the Program behind a shot only with its owner`);
    for (const fx of e.effects) {
      if (fx.kind === "stack") assert.ok(t.stacks.has(fx.name), `${where}: stack name "${fx.name}" only if its owner is seen`);
    }
    if (enemy && e.kind === "projectile" && (e.subtype === "program" || e.subtype === "homing")) seen.enemyShots++;
    if (enemy && e.casting !== null) seen.enemyCasting++;
    if (e.effects.length > 0) seen.statuses++;
  }
  assert.equal(view.zones.length, truth.zones[team].size, `${where}: exactly the zones the team sees`);
  for (const z of view.zones) {
    assert.ok(truth.zones[team].has(z.id), `${where}: zone ${z.id} is not seen by the team`);
    assert.equal(z.program, truth.zones[team].get(z.id), `${where}: the Program behind a zone only with its owner`);
    seen.zones++;
  }
  for (const s of view.structures) {
    const visible = truth.structures[team].has(s.id);
    assert.equal(s.visible, visible, `${where}: structure ${s.mapId} visibility`);
    if (!visible) {
      assert.equal(s.integrity, null, `${where}: unseen structure ${s.mapId} shows no Integrity`);
      assert.equal(s.targetId, null);
    }
    if (s.team !== view.team) assert.equal(s.vision, 0, `${where}: vision radii only of own structures`);
  }
  for (const p of view.players) {
    if (p.team === view.team) continue;
    assert.equal(p.credits, null, `${where}: enemy Credits are private`);
    assert.equal(p.lastHits, null);
    assert.equal(p.alive, null);
    assert.equal(p.respawnTick, null);
    assert.equal(p.programs, null, `${where}: enemy charges are private`);
    if (p.build.programs.length > 0) seen.enemyBuilds++;
  }
  assert.deepEqual(events, truth.events[seat], `${where}: exactly the team's and the seat's own events`);
  for (const ev of events) {
    if (ev.type === "cast" && ev.caster !== view.self.id && view.entities.some((e) => e.id === ev.caster && e.team !== view.team)) seen.enemyCasts++;
    if (ev.type === "cast" && ev.caster === view.self.id) seen.ownCasts++;
  }
}

const NEEDLE: ProgramDef = {
  id: "needle",
  name: "Needle",
  root: {
    block: "act.active",
    castTime: 0.15,
    charges: { block: "act.charges", max: 2, sources: [{ block: "rch.time", seconds: 12 }] },
    do: [{ block: "del.line", range: 13, width: 1.2, speed: 26, onHit: [{ block: "dmg.direct", amount: 30 }, { block: "cc.slow", pct: 0.2, seconds: 0.75 }] }],
  },
};

/**
 * Moves the match until `pred` holds, one command window at a time (see `step` in the test); fails after `windows`
 * windows with `what`.
 */
type Pump = (pred: () => boolean, what: string, windows?: number) => Promise<void>;

/** Buys NEEDLE through a quote and a commit bound to it, as the shop does. */
async function buyNeedle(c: TestClient, pump: Pump): Promise<void> {
  await pump(() => c.views.length > 0, "first view");
  const build = { augments: {}, programs: [NEEDLE] };
  const n = c.cmd({ type: "quote", build });
  await pump(() => c.views.some((v) => v.events.some((e) => e.type === "quote")), `quote answer to ${n}`);
  const q = c.views.flatMap((v) => v.events).find((e) => e.type === "quote");
  assert.ok(q && q.type === "quote" && q.ok, "the quote is accepted");
  assert.ok(q.cost > 0 && q.cost <= 500, `the needle costs ${q.cost}, within the starting Credits`);
  c.cmd({ type: "commit", build, quote: { revision: q.revision, cost: q.cost } });
  await pump(() => c.view?.self.build.programs.some((p) => p.id === "needle") === true, "the purchase");
  const purchase = c.views.flatMap((v) => v.events).find((e) => e.type === "purchase");
  assert.ok(purchase && purchase.type === "purchase" && purchase.cost === q.cost, "the commit charged the quoted cost");
}

test("information: each client's messages hold exactly what its team sees, over a real connection, with Programs", async () => {
  const truths = new Map<number, Truth>();
  const watched: number[] = [0, 4];
  // The match clock is the test's: the match moves one command window at a time, and only once both clients have
  // the view of the last boundary and the server has answered every command they sent. The clients therefore decide
  // on the same views in every run, and the match is the same whatever the machine's load (with a real clock their
  // orders landed whenever the loaded test got to them, and whether a Needle was cast was luck).
  const clock = new ManualClock();
  const server = await startServer({
    port: 0,
    log: () => {},
    clock,
    loading: { countdownMs: 0 },
    seed: 77,
    hooks: { boundary: (_room, match) => truths.set(match.world.tick, recordTruth(match, watched)) },
  });
  const clients: TestClient[] = [];
  try {
    const a = await connect(server.wsUrl, "Red");
    clients.push(a);
    a.send({ t: "create", mode: "4v4", map: "district", bots: "programs" });
    await a.until(() => a.room !== null);
    assert.equal(a.room?.bots, "programs");
    const b = await connect(server.wsUrl, "Green");
    clients.push(b);
    b.send({ t: "join", code: a.room?.code });
    await b.until(() => b.room !== null);
    b.send({ t: "seat", seat: 4 });
    await b.until(() => b.room?.you === 4);
    assert.ok(b.room?.seats.filter((s) => s.human === null).every((s) => s.bot !== "laner" && s.bot !== "jungler" && s.bot !== "denier"), "Program bots on the free seats");
    a.send({ t: "start" });
    await a.until(() => a.running && b.running, 30000, "the clock");
    assert.ok(a.start?.pricing && typeof a.start.pricing === "object", "the start message publishes the pricing in effect");
    let tick = 0;
    const step = async (): Promise<void> => {
      for (const c of clients) await c.until(() => c.answeredCommands() === c.sentCommands, 30000, `the server's answers to the commands of seat ${c.start?.seat}`);
      clock.advance(3 * TICK_MS);
      tick += 3;
      for (const c of clients) await c.until(() => (c.view?.tick ?? -1) >= tick, 30000, `seat ${c.start?.seat}: the view of tick ${tick}`);
    };
    const pump: Pump = async (pred, what, windows = 100) => {
      for (let k = 0; !pred(); k++) {
        if (k >= windows) throw new Error(`${what}: not within ${windows} command windows (at tick ${tick})`);
        await step();
      }
    };
    // Every step of the clock ends half a tick past a boundary, never on one.
    clock.advance(TICK_MS / 2);
    await buyNeedle(a, pump);
    await buyNeedle(b, pump);

    // Both humans walk their top lane towards each other, attack whatever enemy they see and shoot the needle at
    // it when a charge is ready, so that units, shots and statuses come into sight and leave it again.
    const route: Record<string, [number, number][]> = {
      A: [
        [48, 33],
        [90, 26],
        [118, 25],
        [140, 26],
        [100, 44],
        [70, 47],
      ],
      B: [
        [192, 33],
        [150, 26],
        [122, 25],
        [100, 26],
        [140, 44],
        [170, 47],
      ],
    };
    // Every client decides every three seconds of match time (90 ticks), on its view of that window.
    const lastOrder = new Map<TestClient, number>(clients.map((c) => [c, -1000]));
    const leg = new Map<TestClient, number>(clients.map((c) => [c, 0]));
    const decide = (c: TestClient): void => {
      const v = c.view as PlayerView;
      if (v.tick < (lastOrder.get(c) ?? 0) + 90) return;
      lastOrder.set(c, v.tick);
      const enemy = v.entities.find((e) => e.team !== v.team && e.team !== "N" && e.kind !== "projectile");
      const needle = v.self.programs.find((p) => p.id === "needle");
      if (enemy && needle && needle.charges > 0 && Math.hypot(enemy.x - v.self.x, enemy.y - v.self.y) < 12) {
        c.cmd({ type: "cast", program: "needle", x: enemy.x, y: enemy.y });
      } else if (enemy && v.tick % 2 === 0) {
        c.cmd({ type: "attack", target: enemy.id });
      } else {
        const pts = route[v.team];
        const k = leg.get(c) ?? 0;
        const [x, y] = pts[k % pts.length];
        leg.set(c, k + 1);
        c.cmd({ type: "move", x, y });
      }
    };
    while (tick < 30 * 150) {
      for (const c of clients) decide(c);
      await step();
    }

    let checked = 0;
    let sawEnemy = 0;
    let sawHiddenStructure = 0;
    const seen: Seen = { zones: 0, enemyShots: 0, enemyCasts: 0, enemyCasting: 0, statuses: 0, ownCasts: 0, enemyBuilds: 0 };
    for (const [c, team] of [
      [a, 0],
      [b, 1],
    ] as const) {
      const seat = c.start?.seat ?? -1;
      for (const view of c.views) {
        const truth = truths.get(view.tick);
        if (!truth) continue; // the final view of an ended match is taken between boundaries
        checkView(view, team, seat, truth, seen);
        checked++;
        if (view.entities.some((e) => e.team !== view.team && e.team !== "N")) sawEnemy++;
        if (view.structures.some((s) => !s.visible)) sawHiddenStructure++;
      }
      const leaks: string[] = [];
      for (const r of c.received) checkKeys(JSON.parse(r.raw), r.msg.t, leaks);
      assert.deepEqual(Array.from(new Set(leaks)), [], "no field outside the protocol");
    }
    if (process.env.INFO_VERBOSE) console.log(JSON.stringify({ checked, sawEnemy, ...seen }));
    assert.ok(checked > 2500, `checked ${checked} views`);
    assert.ok(sawEnemy > 50, "the clients met enemies, so the check covered units coming into and out of sight");
    assert.ok(sawHiddenStructure > 1000);
    // The Program parts were exercised, not just present.
    assert.ok(seen.enemyBuilds > 1000, `enemy builds with Programs in ${seen.enemyBuilds} views`);
    assert.ok(seen.ownCasts >= 2, `own casts seen: ${seen.ownCasts}`);
    assert.ok(seen.enemyShots + seen.enemyCasts + seen.enemyCasting > 5, `enemy Program activity seen: ${JSON.stringify(seen)}`);
    assert.ok(seen.statuses > 5, `statuses seen: ${seen.statuses}`);
  } finally {
    for (const c of clients) c.close();
    await server.close();
  }
});
