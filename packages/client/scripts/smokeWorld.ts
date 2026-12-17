// The smoke run's world phase (SMOKE_ONLY=world): stills and videos of the kit map, the structures in their states,
// Drones, camps and the base, each next to the same frame in the graybox (the game draws both; a hook switches),
// the light in two settings, the see-through at the Core, the loading report and the frame-time benchmark.
// Runs against a fast balance (structures with less Integrity, the Gate back after 40 s) so that a Gate falls
// within a few minutes; the rules are the core's, only the numbers are smaller (smoke.ts writes the content copy).
// Against a build without the world (the build before it, SMOKE_BUILD=0) it takes the same camera spots and the
// benchmark only.
import { spawnSync } from "node:child_process";
import { existsSync, rmSync } from "node:fs";
import { basename, join } from "node:path";

export interface WorldPage {
  eval<T = unknown>(expr: string): Promise<T>;
  shot(name: string): Promise<string>;
  mouse(type: "mousePressed" | "mouseReleased" | "mouseMoved", x: number, y: number, button?: "left" | "right" | "none"): Promise<void>;
  click(x: number, y: number, button: "left" | "right"): Promise<void>;
  key(code: string, key: string, keyCode: number, type?: "keyDown" | "keyUp" | "press"): Promise<void>;
}

export interface WorldPhaseContext {
  page: WorldPage;
  shotsDir: string;
  tag: string;
  map: string;
  report: Record<string, unknown>;
  failures: string[];
  startClick: number;
  recordVideo(name: string, ms: number, tick: () => Promise<void>): Promise<Record<string, unknown>>;
  measure(seconds: number): Promise<Record<string, number>>;
}

const sleep = (ms: number): Promise<void> => new Promise((r) => setTimeout(r, ms));

interface Fights {
  neutrals: { x: number; y: number; subtype: string; target: number | null }[];
  structures: { mapId: string; kind: string; team: string; x: number; y: number; status: string; vulnerable: boolean; integrity: number | null; target: number | null }[];
}
interface Ent {
  id: number;
  kind: string;
  subtype: string;
  team: string;
  x: number;
  y: number;
  onScreen: boolean;
}

export async function worldPhase(ctx: WorldPhaseContext): Promise<void> {
  const { page, report, failures } = ctx;
  const g = "window.__cyber.game()";
  const hasWorld = await page.eval<boolean>(`typeof ${g}.worldDebug === "function"`);
  report.worldBuild = hasWorld ? "world" : "graybox build (before)";
  const shotName = (n: string): string => (ctx.map === "district" ? n : n.replace(/(\.[a-z0-9]+)$/, `-${ctx.map}$1`));
  const cam = (x: number, y: number, d: number | null, glide = false): Promise<unknown> => page.eval(`${g}.debugCamera(${x}, ${y}, ${d === null ? "null" : d}, ${glide})`);
  const ents = (): Promise<Ent[]> => page.eval<Ent[]>(`(() => { const d = ${g}.debug(); return d.entities; })()`);
  const fights = (): Promise<Fights> => page.eval<Fights>(`JSON.parse(JSON.stringify(${g}.worldFights ? ${g}.worldFights() : { neutrals: [], structures: ${g}.match.map.structures.map((s) => ({ ...s, status: "up", vulnerable: false, integrity: null, target: null })) }))`);
  const mapInfo = await page.eval<{ width: number; height: number; team: string; bases: { team: string; x: number; y: number; r: number }[]; camps: { id: string; x: number; y: number }[] }>(
    `(() => { const m = ${g}.match; return { width: m.map.width, height: m.map.height, team: m.team, bases: m.map.bases, camps: m.map.camps }; })()`,
  );
  /** The same frame with the world and in the graybox, and both side by side (left: graybox, right: world). */
  /** The file a shot was written to (page.shot prefixes the tag and returns "shots/<file>"). */
  const file = (rel: string): string => join(ctx.shotsDir, basename(rel));
  const outName = (name: string): string => (ctx.tag ? `${ctx.tag}-${name}` : name);
  const join2 = (a: string, b: string, name: string): string => {
    const ff = spawnSync("ffmpeg", ["-y", "-loglevel", "error", "-i", file(a), "-i", file(b), "-filter_complex", "hstack=inputs=2", join(ctx.shotsDir, outName(name))], { encoding: "utf8" });
    if (ff.status !== 0) failures.push(`ffmpeg could not join ${name}: ${ff.stderr}`);
    return `shots/${outName(name)}`;
  };
  const pair = async (name: string): Promise<Record<string, string>> => {
    const after = await page.shot(shotName(`${name}.png`));
    if (!hasWorld) return { graybox: after };
    await page.eval(`${g}.debugWorld(false)`);
    await sleep(120);
    const before = await page.shot(shotName(`${name}-graybox.png`));
    await page.eval(`${g}.debugWorld(true)`);
    await sleep(60);
    const both = join2(before, after, shotName(`${name}-before-after.png`));
    // The graybox single is only an input of the pair.
    if (existsSync(file(before))) rmSync(file(before));
    return { world: after, beforeAfter: both };
  };
  const quiet = (): Promise<unknown> =>
    page.eval("(() => { if (document.getElementById('smoke-quiet')) return; const s = document.createElement('style'); s.id = 'smoke-quiet'; s.textContent = '.recap, .hud-death, .hud-banner, .hud-toast { visibility: hidden !important; }'; document.head.appendChild(s); })()");
  await quiet();

  // ---- Loading: the world is drawn once every kit part has arrived or failed.
  if (hasWorld) {
    const t0 = Date.now();
    try {
      await waitFor(page, `(() => { const w = ${g}.worldDebug(); return w.kit !== null || w.library === null; })()`, 60000);
    } catch {
      failures.push("the kit map was not built within 60 s");
    }
    await waitFor(page, `(() => { const l = ${g}.worldDebug().library; return !l || Object.values(l).every((e) => e.state !== 'loading'); })()`, 60000).catch(() => failures.push("world models still loading after 60 s"));
    const wd = await page.eval<Record<string, unknown>>(`JSON.parse(JSON.stringify(${g}.worldDebug()))`);
    report.worldLoad = { msFromStartClickToKit: Date.now() - ctx.startClick, waitedMs: Date.now() - t0, kit: wd.kit, glb: wd.glb };
    report.worldLibrary = wd.library;
    report.worldPlaces = await page.eval(`${g}.worldPlaces()`);
  }
  report.loadedByKind = await page.eval(`(() => {
    const out = {};
    for (const e of performance.getEntriesByType('resource')) {
      const f = e.name.split('?')[0].split('/').pop();
      const kind = /\\.gz$/.test(f) ? 'world (gz)' : /\\.glb$/.test(f) ? 'glb' : /\\.(ogg|mp3)$/.test(f) ? 'sound' : /\\.(js|css)$/.test(f) ? 'code' : /\\.(png|svg|jpg|webp)$/.test(f) ? 'images' : 'other';
      const o = (out[kind] ??= { files: 0, bytes: 0, firstStartMs: 1e9, lastEndMs: 0 });
      o.files++;
      o.bytes += e.encodedBodySize || 0;
      o.firstStartMs = Math.min(o.firstStartMs, Math.round(e.startTime));
      o.lastEndMs = Math.max(o.lastEndMs, Math.round(e.responseEnd));
    }
    return out;
  })()`);

  const own = mapInfo.bases.find((b) => b.team === mapInfo.team) ?? mapInfo.bases[0];
  const enemy = mapInfo.bases.find((b) => b.team !== mapInfo.team) ?? mapInfo.bases[1];
  const shots: Record<string, Record<string, string> | string> & { base?: Record<string, string>; coreProtected?: Record<string, string> } = {};
  report.worldShots = shots;

  // SMOKE_WORLD_PARTS=lane,alleys: only these parts (overview, base, core, gate, lane, camp, gatefall, alleys); the
  // lane part holds the benchmark.
  const parts = (process.env.SMOKE_WORLD_PARTS ?? "").split(",").filter((p) => p.length > 0);
  const want = (p: string): boolean => parts.length === 0 || parts.includes(p);
  if (want("overview")) {
  // ---- Overview of the whole map.
  await cam(mapInfo.width / 2, mapInfo.height / 2 + 6, mapInfo.width > 200 ? 205 : 190);
  await sleep(700);
  shots.overview = await pair("40-overview");

  }
  if (want("base")) {
  // ---- The own base with the shop (and the light in two settings on the same frame).
  const places = hasWorld ? await page.eval<{ part: string; x: number; y: number }[]>(`${g}.worldPlaces()`) : [];
  const mark = places.filter((p) => p.part === "shop_mark").sort((a, b) => Math.hypot(a.x - own.x, a.y - own.y) - Math.hypot(b.x - own.x, b.y - own.y))[0] ?? { x: own.x + (own.team === "A" ? -12 : 12), y: own.y - 8 };
  await cam((mark.x + own.x) / 2, (mark.y + own.y) / 2 + 2, 26);
  await sleep(700);
  shots.base = await pair("41-base-shop");
  if (hasWorld) {
    await page.eval(`${g}.debugLight("bright")`);
    await sleep(120);
    const bright = await page.shot(shotName("42-base-bright.png"));
    await page.eval(`${g}.debugLight("proof")`);
    shots.light = join2(shots.base.world, bright, shotName("42-light-proof-bright.png"));
  }

  }
  // Figures in front of a Core and behind it (the see-through).
  const figs = [
    { id: "lux", dx: -1.6, dy: 4.8, team: mapInfo.team },
    { id: "magpie", dx: 1.8, dy: 5.2, team: mapInfo.team === "A" ? "B" : "A" },
    { id: "hush", dx: -1.2, dy: -4.6, team: mapInfo.team === "A" ? "B" : "A" },
    { id: "opal", dx: 1.5, dy: -5.4, team: mapInfo.team },
  ];
  const placeFigures = async (cx: number, cy: number): Promise<void> => {
    await page.eval(`Promise.all(${JSON.stringify(figs.map((f) => f.id))}.map((id) => window.__cyber.figures ? window.__cyber.figures.request(id) : null)).then(() => 0)`);
    if (hasWorld) await page.eval(`${g}.debugFigures(${JSON.stringify(figs.map((f) => ({ id: f.id, x: cx + f.dx, y: cy + f.dy, team: f.team, yaw: f.dy > 0 ? Math.PI : 0 })))})`);
  };
  if (want("core")) {
  // ---- The own Core, protected, with figures in front of it and behind it: see-through on and off.
  await placeFigures(own.x, own.y);
  await cam(own.x, own.y + 2.5, 27);
  await sleep(900);
  shots.coreProtected = await pair("47-core-protected");
  if (hasWorld) {
    await page.eval(`${g}.debugHoles(false)`);
    await sleep(120);
    const off = await page.shot(shotName("47-core-no-see-through.png"));
    await page.eval(`${g}.debugHoles(true)`);
    shots.coreSeeThrough = join2(off, shots.coreProtected.world, shotName("47-core-see-through.png"));
    await page.eval(`${g}.debugFigures(null)`);
  }

  }
  if (want("gate")) {
  // ---- A Gate, intact (early in the match).
  const f0 = await fights();
  const gate0 = f0.structures.find((s) => s.kind === "gate" && s.team === mapInfo.team) ?? f0.structures[0];
  await cam(gate0.x, gate0.y + 2, 23);
  await sleep(700);
  shots.gateIntact = await pair("46-gate-intact");
  // SMOKE_WORLD_QUICK=1: the stills of the first minute only (for looking at changes quickly).
  if (process.env.SMOKE_WORLD_QUICK === "1") {
    if (hasWorld) report.worldEnd = await page.eval(`JSON.parse(JSON.stringify(${g}.worldDebug()))`);
    return;
  }

  }
  if (want("lane")) {
  // ---- A lane fight at a Node: Drones of both teams near a Node.
  let fightAt: { x: number; y: number; mapId: string } | null = null;
  const until = Date.now() + 120000;
  while (Date.now() < until) {
    const [es, fs] = await Promise.all([ents(), fights()]);
    let best: { x: number; y: number; mapId: string; n: number } | null = null;
    for (const s of fs.structures) {
      if (s.status !== "up" || (s.kind !== "outer" && s.kind !== "middle")) continue;
      const near = es.filter((e) => e.kind === "drone" && Math.hypot(e.x - s.x, e.y - s.y) < 14);
      const teams = new Set(near.map((e) => e.team)).size;
      if (teams === 2 && near.length >= 5 && (!best || near.length > best.n)) best = { x: s.x, y: s.y, mapId: s.mapId, n: near.length };
    }
    if (best) {
      fightAt = best;
      break;
    }
    await sleep(500);
  }
  report.laneFight = fightAt;
  if (!fightAt) failures.push("no lane fight at a Node within 120 s");
  else {
    const es = await ents();
    const near = es.filter((e) => e.kind === "drone" && Math.hypot(e.x - fightAt.x, e.y - fightAt.y) < 14);
    const cx = (fightAt.x + near.reduce((s, e) => s + e.x, 0) / Math.max(1, near.length)) / 2;
    const cy = (fightAt.y + near.reduce((s, e) => s + e.y, 0) / Math.max(1, near.length)) / 2 + 1.5;
    await cam(cx, cy, 24);
    await sleep(500);
    shots.laneNode = await pair("43-lane-node");
    // SMOKE_WORLD_PROFILE=1: what each part of the world costs here (kit map, structure models, unit models).
    if (hasWorld && process.env.SMOKE_WORLD_PROFILE === "1") {
      const prof: Record<string, Record<string, number>> = {};
      for (const [name, k, s, u] of [
        ["all", true, true, true],
        ["none", false, false, false],
        ["kit only", true, false, false],
        ["structures only", false, true, false],
        ["units only", false, false, true],
      ] as const) {
        await page.eval(`${g}.debugWorldParts(${k}, ${s}, ${u})`);
        await sleep(500);
        prof[name] = await benchmark(ctx, page, g, 4);
      }
      await page.eval(`${g}.debugWorld(true)`);
      report.worldProfile = prof;
    }
    // Benchmark: the fight in view, ten figures cycling next to it (a full wave, figures and the world).
    await page.eval(`${g}.debugGpuTimer ? ${g}.debugGpuTimer(true) : false`);
    await page.eval(`${g}.debugShowcase(["lux", "hush", "magpie", "halo", "afk", "oma", "opal", "volty", "mvp", "sudo"], ${cx}, ${cy + 3.5}, 1.5, true)`);
    await sleep(900);
    const withWorld = await benchmark(ctx, page, g);
    let graybox: Record<string, number> | null = null;
    if (hasWorld) {
      await page.eval(`${g}.debugWorld(false)`);
      await sleep(600);
      graybox = await benchmark(ctx, page, g);
      await page.eval(`${g}.debugWorld(true)`);
    }
    await page.shot(shotName("49-benchmark.png"));
    await page.eval(`${g}.debugShowcase(null)`);
    report.worldBenchmark = { world: withWorld, grayboxSameSession: graybox, dronesInView: (await ents()).filter((e) => e.onScreen && (e.kind === "drone" || e.kind === "neutral")).length };
    // The video of the fight: follow the Drones near the Node for 15 s.
    let centre = { x: cx, y: cy };
    report.videoLane = await ctx.recordVideo(shotName("44-lane-fight.mp4"), 15000, async () => {
      const list = (await ents()).filter((e) => (e.kind === "drone" || e.kind === "operative") && Math.hypot(e.x - centre.x, e.y - centre.y) < 13);
      if (list.length > 0) {
        const mx = list.reduce((s, e) => s + e.x, 0) / list.length;
        const my = list.reduce((s, e) => s + e.y, 0) / list.length;
        centre = { x: (mx * 2 + fightAt.x) / 3, y: (my * 2 + fightAt.y) / 3 + 1.5 };
        await cam(centre.x, centre.y, 24, true);
      }
    });
  }

  }
  if (want("camp")) {
  // ---- A camp with a jungler.
  if (mapInfo.camps.length > 0) {
    let camp: { x: number; y: number } | null = null;
    const untilCamp = Date.now() + 120000;
    while (Date.now() < untilCamp) {
      const fs = await fights();
      const fighting = fs.neutrals.filter((n) => n.target !== null && n.subtype !== "relay" && n.subtype !== "wrecker");
      if (fighting.length > 0) {
        camp = { x: fighting[0].x, y: fighting[0].y };
        break;
      }
      await sleep(600);
    }
    report.campFight = camp;
    if (!camp) failures.push("no camp fight seen within 120 s");
    else {
      const c = mapInfo.camps.slice().sort((a, b) => Math.hypot(a.x - camp.x, a.y - camp.y) - Math.hypot(b.x - camp.x, b.y - camp.y))[0];
      await cam((c.x + camp.x) / 2, (c.y + camp.y) / 2 + 1.5, 22);
      await sleep(900);
      shots.camp = await pair("45-camp-jungler");
    }
  }

  }
  if (want("gatefall")) {
  // ---- A Gate falls (the fast balance): down, then recharging; the Core of that team is vulnerable meanwhile.
  let downGate: Fights["structures"][number] | null = null;
  const untilGate = Date.now() + 420000;
  while (Date.now() < untilGate) {
    const fs = await fights();
    downGate = fs.structures.find((s) => s.kind === "gate" && s.status === "down") ?? null;
    if (downGate) break;
    await sleep(700);
  }
  report.gateDown = downGate;
  if (!downGate) failures.push("no Gate went down within 7 minutes");
  else {
    await cam(downGate.x, downGate.y + 2, 23);
    await sleep(2300);
    shots.gateDown = await pair("46-gate-down");
    // The Core of the Gate's team is open now: figures in front of and behind it.
    const core = (await fights()).structures.find((s) => s.kind === "core" && s.team === downGate?.team);
    if (core) {
      await placeFigures(core.x, core.y);
      await cam(core.x, core.y + 2.5, 27);
      await sleep(2400);
      shots.coreVulnerable = await pair("47-core-vulnerable");
      if (hasWorld) await page.eval(`${g}.debugFigures(null)`);
    }
    // Half way through its recharge (the fast balance: 40 s down).
    await cam(downGate.x, downGate.y + 2, 23);
    await sleep(14000);
    shots.gateRecharge = await pair("46-gate-recharge");
    report.gateStates = hasWorld ? await page.eval(`${g}.worldDebug().structures`) : null;
  }

  }

  // ---- A walk through the alleys with the camera on the own Operative.
  if (want("alleys") && ctx.map === "district") {
    const mirror = mapInfo.team === "B";
    // From the base up the top lane (the jungle opens onto the lanes, not onto the base), down the first alley, east
    // along the upper loop and south to the cross alley; a point every 3 m, so that every click lands on walkable
    // ground on screen (the server routes to it).
    const legs = [
      [30, 70],
      [35, 58],
      [41, 46],
      [48, 34],
      [56, 31.8],
      [64, 30.5],
      [64.5, 38],
      [65, 47],
      [84, 45.4],
      [101, 44],
      [104, 60],
      [107, 75],
      [91.5, 75],
      [75, 75],
    ];
    const route: { x: number; y: number }[] = [];
    let filmFrom = 0;
    for (let i = 0; i + 1 < legs.length; i++) {
      const [ax, ay] = legs[i];
      const [bx, by] = legs[i + 1];
      if (ax === 64 && ay === 30.5) filmFrom = route.length;
      const n = Math.max(1, Math.round(Math.hypot(bx - ax, by - ay) / 3));
      for (let s = 0; s < n; s++) route.push({ x: ax + ((bx - ax) * s) / n, y: ay + ((by - ay) * s) / n });
    }
    route.push({ x: legs[legs.length - 1][0], y: legs[legs.length - 1][1] });
    for (const p of route) if (mirror) p.x = mapInfo.width - p.x;
    // Back to the base first (the own Operative may be anywhere, hurt or offline), heal there, then walk.
    await page.eval(`${g}.debugCamera(null, 0, null)`);
    await waitFor(page, `${g}.debug().server && ${g}.debug().server.alive`, 70000).catch(() => failures.push("own Operative not alive for the alley walk"));
    await page.key("KeyY", "y", 89, "press");
    /** A right click towards a map point, inside the part of the screen the HUD leaves free. */
    const towards = async (x: number, y: number): Promise<void> => {
      const d = await page.eval<{ predicted: { x: number; y: number } }>(`${g}.debug()`);
      const me = await page.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${d.predicted.x}, ${d.predicted.y})`);
      const p = await page.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${x}, ${y})`);
      let dx = p.x - me.x;
      let dy = p.y - me.y;
      // Scale the step into the free box (60..1540, 70..590): the action bar, the stats and the minimap take the rest.
      const k = Math.min(1, dx > 0 ? (1540 - me.x) / dx : dx < 0 ? (60 - me.x) / dx : 1, dy > 0 ? (590 - me.y) / dy : dy < 0 ? (70 - me.y) / dy : 1);
      dx *= Math.max(0, k);
      dy *= Math.max(0, k);
      await page.click(me.x + dx, me.y + dy, "right");
    };
    const home = { x: own.x + (own.team === "A" ? 7 : -7), y: own.y };
    const untilHome = Date.now() + 40000;
    while (Date.now() < untilHome) {
      await towards(home.x, home.y);
      const ok = await page.eval<boolean>(`(() => { const v = ${g}.latest; const d = ${g}.debug(); return !!v && v.self.alive && v.self.integrity > 0.85 * v.self.maxIntegrity && Math.hypot(d.predicted.x - ${home.x}, d.predicted.y - ${home.y}) < 4; })()`);
      if (ok) break;
      await sleep(700);
    }
    let k = 0;
    const walk = async (): Promise<void> => {
      const d = await page.eval<{ predicted: { x: number; y: number } }>(`${g}.debug()`);
      // The nearest route point ahead, then a click two points (6 m) further on.
      for (let j = k; j < Math.min(route.length, k + 6); j++) if (Math.hypot(route[j].x - d.predicted.x, route[j].y - d.predicted.y) < 1.6) k = j + 1;
      const t = route[Math.min(route.length - 1, k + 1)];
      await towards(t.x, t.y);
    };
    // Up the lane to the first alley, then film.
    const untilStart = Date.now() + 40000;
    while (Date.now() < untilStart) {
      await walk();
      if (k >= filmFrom) break;
      await sleep(500);
    }
    report.videoAlleys = await ctx.recordVideo(shotName("48-alleys.mp4"), 16000, walk);
    report.alleyRouteReached = k;
    await page.key("KeyY", "y", 89, "press");
  }
  if (hasWorld) report.worldEnd = await page.eval(`JSON.parse(JSON.stringify(${g}.worldDebug()))`);
  void enemy;
}

async function benchmark(ctx: WorldPhaseContext, page: WorldPage, g: string, seconds = 6): Promise<Record<string, number>> {
  const before = await page.eval<{ gpuMs: number; gpuFrames: number; calls: number; triangles: number; frames: number }>(`({ ...${g}.perf })`);
  const m = await ctx.measure(seconds);
  const after = await page.eval<{ gpuMs: number; gpuFrames: number; calls: number; triangles: number; frames: number }>(`({ ...${g}.perf })`);
  const frames = Math.max(1, (after.frames ?? 0) - (before.frames ?? 0));
  const gpuFrames = (after.gpuFrames ?? 0) - (before.gpuFrames ?? 0);
  return {
    ...m,
    gpuMs: gpuFrames > 0 ? Number((((after.gpuMs ?? 0) - (before.gpuMs ?? 0)) / gpuFrames).toFixed(2)) : NaN,
    drawCalls: after.calls !== undefined ? Math.round(((after.calls ?? 0) - (before.calls ?? 0)) / frames) : NaN,
    triangles: after.triangles !== undefined ? Math.round(((after.triangles ?? 0) - (before.triangles ?? 0)) / frames) : NaN,
  };
}

async function waitFor(page: WorldPage, expr: string, ms: number): Promise<void> {
  const until = Date.now() + ms;
  while (Date.now() < until) {
    if (await page.eval<boolean>(`(() => { try { return !!(${expr}); } catch { return false; } })()`)) return;
    await sleep(250);
  }
  throw new Error(`timed out: ${expr}`);
}
