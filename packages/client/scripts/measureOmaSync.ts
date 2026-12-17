// Measure exact 60 FPS timing of OMA's basic attacks (ranged 1..4, melee 1..3) and all active
// Program casts (W sweep, E ripple, R contact, D stride, F buffer) against the live server.
// Verifies animation strike/stamp/mark, VFX burst/trail/beam, and authoritative damage/shield
// events land within <= 2 frames (33.4 ms) at 60 FPS, plus W/R reach, R dead-gap, and D freeze checks.
import type { ChildProcess } from "node:child_process";
import { cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, relative, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { commitBuild, createDrone, getEntity, grantCredits } from "@cyberlane/sim";
import type { RunningServer } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { launchChrome, sleep, Tab } from "./cdp.ts";

interface StageMatch {
  ctx: MatchContext;
  world: World;
}

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const TAG = process.env.SYNC_TAG ?? "r3";
const OUT = process.env.SYNC_OUT ? resolve(process.env.SYNC_OUT) : join(repo, "tmp", "remote-out", "oma-sync-measure");
const DIST = process.env.SYNC_DIST ? resolve(process.env.SYNC_DIST) : join(repo, "tmp", "oma-sync-dist");
const REBUILD = process.env.SYNC_BUILD !== "0";
const W = 1600;
const H = 900;
const ANGLE = process.env.OMA_ANGLE ?? "vulkan";

type Job = { fn: (m: StageMatch) => unknown; resolve: (v: unknown) => void; reject: (e: unknown) => void };
const jobs: Job[] = [];
let activeRoomCode = "";
let observerSeat = -1;
const serverEvents: Array<Record<string, unknown>> = [];

const hook = (room: { code?: string }, match: StageMatch): void => {
  if (activeRoomCode && room?.code && room.code !== activeRoomCode) return;
  if (observerSeat >= 0) {
    for (const e of match.world.events) {
      if (e.type === "damage" && e.instance.attackerSeat === observerSeat) {
        serverEvents.push({
          type: "damage",
          tick: e.tick,
          targetId: e.targetId,
          amount: e.amount,
          sourceKind: e.instance.sourceKind,
          program: e.instance.programId ?? null,
        });
      }
    }
  }
  for (const j of jobs.splice(0)) {
    try {
      j.resolve(j.fn(match));
    } catch (e) {
      j.reject(e);
    }
  }
};

function stage<T>(what: string, fn: (m: StageMatch) => T): Promise<T> {
  return new Promise<T>((resolve, reject) => {
    const t = setTimeout(() => reject(new Error(`stage timeout (${what})`)), 12000);
    jobs.push({ fn, resolve: (v) => (clearTimeout(t), resolve(v as T)), reject: (e) => (clearTimeout(t), reject(e)) });
  });
}

function put(e: Entity, x: number, y: number): void {
  e.x = x;
  e.y = y;
  e.prevX = x;
  e.prevY = y;
  e.path.length = 0;
  e.pathIdx = 0;
}

async function pressKey(tab: Tab, code: string, k: string, keyCode: number): Promise<void> {
  const ev = { code, key: k, windowsVirtualKeyCode: keyCode, nativeVirtualKeyCode: keyCode };
  await tab.send("Input.dispatchKeyEvent", { type: "keyDown", ...ev });
  await sleep(45);
  await tab.send("Input.dispatchKeyEvent", { type: "keyUp", ...ev });
}

let chromePid: number | undefined;
let tmpDir: string | undefined;
function cleanup(): void {
  if (chromePid) {
    try { process.kill(-chromePid, "SIGKILL"); } catch {}
  }
  if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
}
for (const sig of ["SIGINT", "SIGTERM"] as const) process.on(sig, () => (cleanup(), process.exit(130)));

const INSTALL_PROBE = `((foeSeat) => {
  const g = window.__cyber.game();
  const state = {
    phase: "init",
    events: [],
    frames: [],
    frameIdx: 0,
    nextShotUid: 1,
  };
  window.__omaProbe = state;

  const selfId = () => g.latest?.self?.id ?? -1;
  const foeId = () => {
    const p = g.latest?.players?.find((x) => x.seat === foeSeat);
    return p ? p.entityId : -1;
  };
  const clock = () => {
    const ms = performance.now();
    return {
      ms,
      est: g.timeline ? g.timeline.now(ms) : 0,
      renderTick: g.timeline ? g.timeline.renderTick(ms) : 0,
      latestTick: g.latest?.tick ?? 0,
    };
  };
  const logEv = (kind, data) => {
    state.events.push({ phase: state.phase, kind, ...clock(), ...data });
  };
  const tagShots = () => {
    for (const s of g.attackPred?.shots ?? []) {
      if (!s.__uid) s.__uid = state.nextShotUid++;
    }
  };

  // Attack hooks
  const wrapPrep = (origFn) => (...args) => {
    const [id, targetId, readyIn] = args;
    const fig = g.units.figureOf(id);
    const before = fig?.director?.preparedAttackMarker ?? null;
    origFn(...args);
    if (id === selfId()) {
      const d = fig?.director;
      if (before === null && d?.preparedAttackMarker !== null) {
        logEv("prepAttack", { targetId, readyIn, clip: d.action?.playClip ?? null, markAtSec: d.action?.markAt ?? null });
      }
    }
  };
  g.units.prepAttack = wrapPrep(g.units.prepAttack.bind(g.units));
  g.units.retimePrepAttack = wrapPrep(g.units.retimePrepAttack.bind(g.units));

  const origAtkStart = g.units.attackStart.bind(g.units);
  g.units.attackStart = (...args) => {
    const [id, targetId, predicted] = args;
    origAtkStart(...args);
    if (id === selfId()) {
      const d = g.units.figureOf(id)?.director;
      const act = d?.action;
      logEv("attackStart", {
        targetId,
        predicted: Boolean(predicted),
        clip: act?.playClip ?? null,
        markAtSec: act?.markAt ?? null,
        mark: act?.mark ?? null,
        variant: d?.lastAttackVariant ?? null,
      });
    }
  };

  // Cast / dash hooks
  const origSendCast = g.sendCast.bind(g);
  g.sendCast = (slot, info, r, stageIdx, t0) => {
    const n = origSendCast(slot, info, r, stageIdx, t0);
    logEv("sendCast", { n, program: info?.id ?? null, shapeKind: info?.stages?.[stageIdx]?.shape?.kind ?? null });
    return n;
  };

  const origRetimeCast = g.units.retimeCast.bind(g.units);
  g.units.retimeCast = (id, clip, remaining, time, predicted) => {
    origRetimeCast(id, clip, remaining, time, predicted);
    if (id === selfId() && remaining <= 0.004) {
      logEv("castMarker", { clip, remaining });
    }
  };

  const origReleaseSync = g.castPred.releaseRenderSynced.bind(g.castPred);
  g.castPred.releaseRenderSynced = (n, nowMs) => {
    logEv("castPredRelease", { n });
    return origReleaseSync(n, nowMs);
  };

  const origCastFx = g.triggerFigureCastFx.bind(g);
  g.triggerFigureCastFx = (unitId, kind, ax, ay, dx, dy, color, nowSec) => {
    if (unitId === selfId()) logEv("castFx", { castKind: kind });
    return origCastFx(unitId, kind, ax, ay, dx, dy, color, nowSec);
  };

  const origStreak = g.vfx.castStreak.bind(g.vfx);
  let lastStreakPhase = "";
  g.vfx.castStreak = (...args) => {
    if (state.phase !== lastStreakPhase) {
      lastStreakPhase = state.phase;
      logEv("directStrikeBeam", { x: args[0], h: args[1], y: args[2], len: args[5] });
    }
    return origStreak(...args);
  };

  if (g.figureFx?.startAttackTrail) {
    const origTrail = g.figureFx.startAttackTrail.bind(g.figureFx);
    g.figureFx.startAttackTrail = (now, unitId, figId, kind, color, ox, oy, dx, dy, initPos, combo) => {
      const res = origTrail(now, unitId, figId, kind, color, ox, oy, dx, dy, initPos, combo);
      if (unitId === selfId()) logEv("trailStart", { trailKind: kind, combo, bornSec: res?.born ?? now });
      return res;
    };
  }

  const origAttackUpdate = g.attackPred.update.bind(g.attackPred);
  g.attackPred.update = (now, est, p, at, alive, render) => {
    const before = new Set(g.attackPred.shots);
    const fired = origAttackUpdate(now, est, p, at, alive, render);
    tagShots();
    const after = new Set(g.attackPred.shots);
    for (const s of before) {
      if (!after.has(s)) {
        const t = g.lastPos.get(s.target);
        const dist = t ? Math.hypot(t.x - s.x, t.y - s.y) : null;
        logEv("predFlightRemoved", {
          uid: s.__uid,
          hitTick: s.hitTick,
          hideBolt: Boolean(s.hideBolt),
          distEdge: dist !== null && t ? Number((dist - t.radius).toFixed(3)) : null,
        });
      }
    }
    return fired;
  };

  const origMuzzle = g.attackPred.muzzlePoint.bind(g.attackPred);
  g.attackPred.muzzlePoint = (...args) => {
    const s = origMuzzle(...args);
    tagShots();
    if (s) logEv("predMuzzlePoint", { uid: s.__uid, target: s.target, launchTick: s.launchTick, hitTick: s.hitTick });
    return s;
  };

  const origDamage = g.combat.damage.bind(g.combat);
  g.combat.damage = (ev, target, source, self, shape, flight, now, rig, displayed) => {
    if (ev.attacker === selfId()) {
      logEv("combatDamage", {
        evTick: ev.tick,
        sourceKind: ev.sourceKind,
        program: ev.program ?? null,
        target: ev.target,
        amount: ev.amount,
        flightUid: flight?.__uid ?? null,
      });
    }
    return origDamage(ev, target, source, self, shape, flight, now, rig, displayed);
  };

  const origHit = g.units.hit.bind(g.units);
  g.units.hit = (id, impact, dx, dy, color) => {
    if (id === foeId()) logEv("targetHit", { target: id });
    return origHit(id, impact, dx, dy, color);
  };

  const origRender = g.renderer.render.bind(g.renderer);
  const tmpV = g.fxTmp.clone();
  const origCastPredDraw = g.castPred.draw.bind(g.castPred);
  let lastCastPredShapes = [];
  g.castPred.draw = (est, nowMs, self, units, unitAt, color, out, renderTick) => {
    lastCastPredShapes = [];
    return origCastPredDraw(est, nowMs, self, units, unitAt, color, (shape, style, shot) => {
      lastCastPredShapes.push({ kind: shape.kind, opacity: Number((style.opacity ?? 1).toFixed(2)), progress: style.progress ?? null });
      out(shape, style, shot);
    }, renderTick);
  };

  g.renderer.render = (scene, camera) => {
    const res = origRender(scene, camera);
    if (scene !== g.scene) return res;
    if (state.phase !== "init" && state.phase !== "pause" && state.phase !== "done") {
      const sid = selfId();
      const fid = foeId();
      const c = clock();
      const fig = g.units.figureOf(sid);
      const d = fig?.director;
      const act = d?.action;
      const ownPos = g.lastPos.get(sid);
      const foePos = g.lastPos.get(fid);
      let caneFwd = null, caneH = null, caneRight = null;
      if (ownPos && g.units.boneWorld(sid, "cane_tip", tmpV)) {
        const dx = foePos ? foePos.x - ownPos.x : 1;
        const dy = foePos ? foePos.y - ownPos.y : 0;
        const len = Math.hypot(dx, dy) || 1;
        caneFwd = ((tmpV.x - ownPos.x) * dx + (tmpV.z - ownPos.y) * dy) / len;
        caneRight = ((tmpV.x - ownPos.x) * (-dy) + (tmpV.z - ownPos.y) * dx) / len;
        caneH = tmpV.y;
      }
      tagShots();
      const predShots = (g.attackPred?.shots ?? []).map((s) => {
        const t = g.lastPos.get(s.target);
        const dist = t ? Math.hypot(t.x - s.x, t.y - s.y) : null;
        return {
          uid: s.__uid,
          vis: !s.awaitingMuzzle && !s.hideBolt && s.withdrawn === null,
          hideBolt: Boolean(s.hideBolt),
          hitTick: s.hitTick,
          edgeDist: dist !== null && t ? Number((dist - t.radius).toFixed(3)) : null,
        };
      });
      let clipTime = null;
      const topTrack = d?.tracks?.[d.tracks.length - 1];
      if (topTrack && typeof topTrack.time === "function") {
        clipTime = topTrack.time(c.ms / 1000);
      }
      state.frames.push({
        f: state.frameIdx++,
        phase: state.phase,
        ms: Number(c.ms.toFixed(2)),
        est: Number(c.est.toFixed(3)),
        rt: Number(c.renderTick.toFixed(3)),
        chosen: d?.chosen ?? null,
        clip: act?.playClip ?? topTrack?.playClip ?? null,
        clipTime: clipTime !== null ? Number(clipTime.toFixed(4)) : null,
        ownX: ownPos ? Number(ownPos.x.toFixed(3)) : null,
        ownY: ownPos ? Number(ownPos.y.toFixed(3)) : null,
        shield: Number((g.latest?.self?.shield ?? 0).toFixed(1)),
        distToFoe: ownPos && foePos ? Number(Math.hypot(foePos.x - ownPos.x, foePos.y - ownPos.y).toFixed(3)) : null,
        caneFwd: caneFwd !== null ? Number(caneFwd.toFixed(3)) : null,
        caneH: caneH !== null ? Number(caneH.toFixed(3)) : null,
        caneRight: caneRight !== null ? Number(caneRight.toFixed(3)) : null,
        predShots,
        castShapes: lastCastPredShapes.slice(),
      });
    }
    return res;
  };
})`;

interface ProbeEvent {
  phase: string;
  kind: string;
  ms: number;
  est: number;
  renderTick: number;
  [k: string]: unknown;
}

interface ProbeFrame {
  f: number;
  phase: string;
  ms: number;
  est: number;
  rt: number;
  chosen: string | null;
  clip: string | null;
  clipTime: number | null;
  ownX: number | null;
  ownY: number | null;
  shield: number;
  distToFoe: number | null;
  caneFwd: number | null;
  caneH: number | null;
  caneRight: number | null;
  predShots: Array<{ uid: number; vis: boolean; hideBolt: boolean; hitTick: number | null; edgeDist: number | null }>;
  castShapes: Array<{ kind: string; opacity: number; progress: number | null }>;
}

const r1 = (v: number | null): number | null => (v === null ? null : Number(v.toFixed(1)));
const toF60 = (ms: number | null): string => (ms === null ? "-" : `${(ms / 16.667).toFixed(2)}f`);

function analyzeBasicPhase(phase: string, events: ProbeEvent[], frames: ProbeFrame[]) {
  const pe = events.filter((e) => e.phase === phase);
  const pf = frames.filter((f) => f.phase === phase);
  const dmgs = pe.filter((e) => e.kind === "combatDamage" && e.sourceKind === "basicAttack");
  return dmgs.map((d, i) => {
    const prevDmg = i > 0 ? dmgs[i - 1].ms : -Infinity;
    const atkStarts = pe.filter((e) => e.kind === "attackStart" && e.ms >= Math.max(prevDmg - 120, d.ms - 650) && e.ms <= d.ms + 40);
    const atk = atkStarts.at(-1) ?? null;
    const relMs = atk ? (typeof atk.markAtSec === "number" ? (atk.markAtSec as number) * 1000 : atk.ms) : null;
    const trail = pe.filter((e) => e.kind === "trailStart" && relMs !== null && Math.abs(e.ms - relMs) <= 120).at(-1) ?? null;
    const hit = pe.find((e) => e.kind === "targetHit" && Math.abs(e.ms - d.ms) <= 35) ?? null;
    const uid = d.flightUid as number | null;
    const visFrames = uid !== null ? pf.filter((fr) => fr.predShots.some((s) => s.uid === uid && s.vis)) : [];
    const projLastVisMs = visFrames.length > 0 ? visFrames.at(-1)!.ms : null;
    const projLastEdge = visFrames.length > 0 ? (visFrames.at(-1)!.predShots.find((s) => s.uid === uid)?.edgeDist ?? null) : null;
    const remEv = uid !== null ? pe.find((e) => e.kind === "predFlightRemoved" && e.uid === uid) : null;
    const isMelee = phase.startsWith("melee");
    // Physical cane peak: lowest cane_tip for melee downward chop, max forward for ranged thrust.
    const near = relMs !== null ? pf.filter((fr) => fr.ms >= relMs - 90 && fr.ms <= relMs + 110 && fr.caneFwd !== null && fr.caneH !== null) : [];
    let peakMs: number | null = null;
    let maxFwd: number | null = null;
    if (near.length > 0) {
      let best = near[0];
      for (const fr of near) {
        if (maxFwd === null || (fr.caneFwd as number) > maxFwd) maxFwd = fr.caneFwd as number;
        if (isMelee ? (fr.caneH as number) < (best.caneH as number) : (fr.caneFwd as number) > (best.caneFwd as number)) best = fr;
      }
      peakMs = best.ms;
    }
    return {
      phase,
      index: i + 1,
      clip: (atk?.clip as string | null) ?? null,
      evTick: d.evTick as number,
      relMs: r1(relMs),
      peakMs: r1(peakMs),
      trailMs: r1(trail ? trail.ms : null),
      projLastVisMs: r1(projLastVisMs),
      projLastEdge,
      projRemMs: r1(remEv ? remEv.ms : null),
      damageMs: r1(d.ms),
      flashMs: r1(hit ? hit.ms : null),
      maxCaneFwdM: maxFwd !== null ? Number(maxFwd.toFixed(3)) : null,
      deltaRelToDmgMs: relMs !== null ? r1(d.ms - relMs) : null,
      deltaPeakToDmgMs: peakMs !== null ? r1(d.ms - peakMs) : null,
      deltaTrailToDmgMs: trail ? r1(d.ms - trail.ms) : null,
      deltaProjRemToDmgMs: remEv ? r1(d.ms - remEv.ms) : null,
    };
  });
}

function analyzeCastPhase(phase: string, program: string, events: ProbeEvent[], frames: ProbeFrame[]) {
  const pe = events.filter((e) => e.phase === phase);
  const pf = frames.filter((f) => f.phase === phase);
  const sent = pe.find((e) => e.kind === "sendCast" && e.program === program) ?? null;
  const marker = pe.find((e) => e.kind === "castMarker") ?? null;
  const fx = pe.find((e) => e.kind === "castFx") ?? null;
  const predRel = pe.find((e) => e.kind === "castPredRelease") ?? null;
  const beam = pe.find((e) => e.kind === "directStrikeBeam") ?? null;
  const dmg = pe.find((e) => e.kind === "combatDamage" && e.program === program) ?? null;
  const hit = dmg ? pe.find((e) => e.kind === "targetHit" && Math.abs(e.ms - dmg.ms) <= 35) ?? null : null;

  const winFrames = sent ? pf.filter((fr) => fr.ms >= sent.ms && fr.ms <= sent.ms + 750) : pf;
  const maxCaneFwd = winFrames.reduce<number | null>((m, fr) => (fr.caneFwd === null ? m : m === null ? fr.caneFwd : Math.max(m, fr.caneFwd)), null);
  const minDistFoe = winFrames.reduce<number | null>((m, fr) => (fr.distToFoe === null ? m : m === null ? fr.distToFoe : Math.min(m, fr.distToFoe)), null);

  // Check wind-up dead gap before burst/beam (especially for R target brackets)
  let windupGapMs: number | null = null;
  const burstMs = beam?.ms ?? fx?.ms ?? predRel?.ms ?? null;
  if (sent && burstMs !== null) {
    const preFrames = pf.filter((fr) => fr.ms >= sent.ms + 16 && fr.ms < burstMs - 5);
    const drawn = preFrames.filter((fr) => fr.castShapes.length > 0);
    if (drawn.length > 0) {
      windupGapMs = r1(Math.max(0, burstMs - drawn.at(-1)!.ms - 17));
    }
  }

  // Check premature full-opacity area burst before marker (for E ripple and W sweep)
  let prematureBurstFrames = 0;
  if (sent && marker) {
    prematureBurstFrames = pf.filter(
      (fr) => fr.ms >= sent.ms && fr.ms < marker.ms - 20 && fr.castShapes.some((s) => s.opacity >= 0.7 && s.kind !== "target"),
    ).length;
  }

  // Self-shield gain frame (for F buffer)
  let shieldGainMs: number | null = null;
  if (program === "buffer" && sent) {
    const shFr = pf.find((fr) => fr.ms >= sent.ms && fr.shield > 0);
    shieldGainMs = shFr ? r1(shFr.ms) : null;
  }

  // Dash checks (for D stride)
  let dashMoveStartMs: number | null = null;
  let dashIdleFreezeFrames = 0;
  let dashLeapFrames = 0;
  if (program === "stride" && sent) {
    const startFr = pf.find((fr) => fr.ms >= sent.ms && fr.ownX !== null) ?? null;
    if (startFr && startFr.ownX !== null && startFr.ownY !== null) {
      const movedFr = pf.find((fr) => fr.ms >= sent.ms && fr.ownX !== null && Math.hypot(fr.ownX - startFr.ownX!, fr.ownY! - startFr.ownY!) > 0.14);
      dashMoveStartMs = movedFr ? r1(movedFr.ms) : null;
      const checkEnd = (dashMoveStartMs ?? sent.ms + 280) + 220;
      const span = pf.filter((fr) => fr.ms >= sent.ms + 20 && fr.ms <= checkEnd);
      dashIdleFreezeFrames = span.filter((fr) => fr.chosen === "idle").length;
      dashLeapFrames = span.filter((fr) => fr.chosen === "dash" && (fr.clipTime ?? 0) >= 0.06).length;
    }
  }

  const eventMs = dmg ? dmg.ms : shieldGainMs ?? dashMoveStartMs;
  return {
    phase,
    program,
    sentMs: r1(sent ? sent.ms : null),
    markerMs: r1(marker ? marker.ms : null),
    fxMs: r1(fx ? fx.ms : null),
    beamMs: r1(beam ? beam.ms : null),
    eventMs: r1(eventMs),
    flashMs: r1(hit ? hit.ms : null),
    deltaMarkerToFxMs: marker && fx ? r1(fx.ms - marker.ms) : null,
    deltaMarkerToEventMs: marker && eventMs !== null ? r1(eventMs - marker.ms) : null,
    deltaFxToEventMs: fx && eventMs !== null ? r1(eventMs - fx.ms) : null,
    maxCaneFwdM: maxCaneFwd !== null ? Number(maxCaneFwd.toFixed(3)) : null,
    minDistFoeM: minDistFoe !== null ? Number(minDistFoe.toFixed(3)) : null,
    windupGapMs,
    prematureBurstFrames,
    dashIdleFreezeFrames,
    dashLeapFrames,
  };
}

async function main(): Promise<number> {
  mkdirSync(OUT, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), `oma-sync-${TAG}-`));

  if (REBUILD) {
    console.log(`[${TAG}] building client into ${relative(repo, DIST)} ...`);
    await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
  }

  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;
  try {
    const contentDir = join(tmpDir, "content");
    cpSync(join(repo, "content"), contentDir, { recursive: true });
    server = await startServer({
      port: 0,
      speed: 1,
      staticDir: DIST,
      logDir: join(tmpDir, "logs"),
      log: () => {},
      contentDir,
      hooks: { boundary: hook },
    });

    const gpuArgs = ANGLE === "swiftshader"
      ? ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
      : ANGLE === "vulkan"
        ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"]
        : ["--enable-gpu", "--use-gl=angle", "--use-angle=gl-egl", "--ozone-platform=x11", "--ignore-gpu-blocklist"];

    const launched = await launchChrome(join(tmpDir, "profile"), `${W},${H}`, [
      "--hide-scrollbars",
      "--autoplay-policy=no-user-gesture-required",
      ...gpuArgs,
    ]);
    chrome = launched.chrome;
    chromePid = chrome.pid;
    const tab = await Tab.open(launched.devtools);
    await tab.send("Page.enable");
    await tab.send("Runtime.enable");
    await tab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
    const pageErrors: string[] = [];
    tab.on((method, params) => {
      if (method === "Runtime.exceptionThrown") pageErrors.push(JSON.stringify(params));
      else if (method === "Runtime.consoleAPICalled" && params.type === "error") {
        const args = (params.args as { value?: string; description?: string }[] | undefined) ?? [];
        pageErrors.push(args.map((a) => a.value ?? a.description ?? "").join(" "));
      }
    });

    await tab.send("Page.navigate", { url: `${server.httpUrl}?capture=0` });
    await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "lobby", 30000);
    await tab.eval(`(() => {
      const n = document.querySelector('.lobby-name'); if (n) { n.value = 'OMA'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
      document.querySelector('.lobby-create')?.click();
    })()`);
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 15000);
    activeRoomCode = await tab.eval<string>("window.__cyber.room?.code ?? ''");
    await sleep(200);
    await tab.eval(`document.querySelector('.figure-tile[data-figure="oma"]')?.click()`);
    await sleep(200);
    const g = "window.__cyber.game()";
    await tab.eval("document.querySelector('.lobby-start')?.click()");
    await tab.waitFor(`window.__cyber.inGame && ${g}`, "match start", 30000);

    const info = await tab.eval<{ seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[] }>(
      `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })) }; })()`,
    );
    observerSeat = info.seat;
    const mine = info.team;
    const side = (x: number): number => (mine === "A" ? x : 240 - x);
    const fwd = mine === "A" ? 1 : -1;
    const enemySeat = info.roster.find((r) => r.team !== mine)?.seat ?? 4;
    const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
    const foeE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[enemySeat].entityId) as Entity;
    const spot = { x: side(112), y: 28.7 };
    const catalogue = JSON.parse(readFileSync(join(repo, "content/catalogue.json"), "utf8")) as { programs: { id: string; def: unknown }[] };
    const wantIds = ["needle", "sweep", "ripple", "contact", "stride", "buffer"];
    const programs = wantIds.map((id) => catalogue.programs.find((x) => x.id === id)!.def);

    await stage("setup arena", (m) => {
      const controllers = Reflect.get(m, "bots") as Array<unknown> | undefined;
      if (controllers) controllers[enemySeat] = null;
      grantCredits(m.world, info.seat, 50000, "passive");
      const q = commitBuild(m.ctx, m.world, info.seat, { augments: { compute: 12 }, programs: programs as never });
      if (!q.ok) throw new Error(`commitBuild failed: ${q.reason}`);
      for (const ps of m.world.players[info.seat].programs) {
        ps.charges = ps.prog.maxCharges;
        ps.fill = 0;
      }
      for (const e of [selfE(m), foeE(m)]) e.hp = e.maxHp = 12000;
      for (const r of info.roster) {
        if (r.seat === info.seat || r.seat === enemySeat) continue;
        const oe = getEntity(m.world, m.world.players[r.seat].entityId);
        if (oe) {
          oe.atkReadyTick = m.world.tick + 4000;
          put(oe, side(180), 28.7);
        }
      }
      put(selfE(m), spot.x, spot.y);
      put(foeE(m), spot.x + fwd * 4.85, spot.y + 0.15);
      foeE(m).atkReadyTick = m.world.tick + 4000;
      for (let i = 0; i < 4; i++) {
        createDrone(m.ctx, m.world, selfE(m).team === 0 ? 0 : 1, 0, i < 2 ? "melee" : "ranged", spot.x - fwd * (2.6 + i * 0.9), spot.y - 3.0);
      }
    });
    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 1.9}, ${spot.y}, 24, false)`);
    await tab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      const me = a.figures.find(f => f.seat === ${g}.match.seat);
      return me && me.figure === 'oma' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
    })()`, "figures ready", 45000);
    // Let District world kit and shaders settle cleanly before timed attack #1 (prevents initial shader-compile hitch).
    await sleep(1800);

    await tab.eval(`(${INSTALL_PROBE})(${enemySeat})`);
    const targetAlias = await stage("target alias", (m) => foeE(m).alias[selfE(m).team === 0 ? 0 : 1]);
    const foe = () => tab.eval<{ x: number; y: number; sx: number; sy: number }>(`${g}.assetDebug().figures.find(f => f.seat === ${enemySeat})`);

    const resetFor = async (dist: number) => {
      await stage(`reset dist=${dist}`, (m) => {
        const me = selfE(m);
        const fo = foeE(m);
        me.hp = me.maxHp = 12000;
        fo.hp = fo.maxHp = 12000;
        me.targetId = 0;
        fo.targetId = 0;
        fo.atkReadyTick = m.world.tick + 4000;
        me.atkReadyTick = Math.max(me.atkReadyTick, m.world.tick + 12);
        put(me, spot.x, spot.y);
        put(fo, spot.x + fwd * dist, spot.y + 0.08);
        for (const ps of m.world.players[info.seat].programs) {
          ps.charges = ps.prog.maxCharges;
          ps.fill = 0;
        }
      });
      await sleep(320);
    };

    // 1. RANGED 1..4
    await tab.eval(`window.__omaProbe.phase = "ranged"`);
    await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
    await tab.waitFor(`window.__omaProbe.events.filter(e => e.phase === "ranged" && e.kind === "combatDamage").length >= 4`, "4 ranged hits", 8000);
    await sleep(300);
    await pressKey(tab, "KeyS", "s", 83);
    await tab.eval(`window.__omaProbe.phase = "pause"`);
    await sleep(450);

    // 2. MELEE 1..3 (1.35 m close range, matching recordOmaMatch)
    await resetFor(1.35);
    await tab.eval(`window.__omaProbe.phase = "melee"`);
    await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
    await tab.waitFor(`window.__omaProbe.events.filter(e => e.phase === "melee" && e.kind === "combatDamage").length >= 3`, "3 melee hits", 8000);
    await sleep(300);
    await pressKey(tab, "KeyS", "s", 83);
    await tab.eval(`window.__omaProbe.phase = "pause"`);
    await sleep(450);

    // 3. Cast W (sweep cone) at close 1.38 m (worst-case reach test, matching combat film!)
    await resetFor(1.38);
    let f = await foe();
    await tab.eval(`window.__omaProbe.phase = "cast_W"`);
    await tab.eval(`${g}.foreignCommand({type:"cast",program:"sweep",x:${f.x},y:${f.y}},"script")`);
    await tab.waitFor(`window.__omaProbe.events.filter(e => e.phase === "cast_W" && e.kind === "combatDamage").length >= 1`, "W damage", 4000);
    await sleep(550);
    await tab.eval(`window.__omaProbe.phase = "pause"`);
    await sleep(300);

    // 4. Cast E (ripple circle) at 3.0 m
    await resetFor(3.0);
    f = await foe();
    await tab.eval(`window.__omaProbe.phase = "cast_E"`);
    await tab.eval(`${g}.foreignCommand({type:"cast",program:"ripple",x:${f.x},y:${f.y}},"script")`);
    await tab.waitFor(`window.__omaProbe.events.filter(e => e.phase === "cast_E" && e.kind === "combatDamage").length >= 1`, "E damage", 4000);
    await sleep(550);
    await tab.eval(`window.__omaProbe.phase = "pause"`);
    await sleep(300);

    // 5. Cast R (contact direct-strike) at close 1.35 m (worst-case reach + dead-gap test!)
    await resetFor(1.35);
    await tab.eval(`window.__omaProbe.phase = "cast_R"`);
    await tab.eval(`${g}.foreignCommand({type:"cast",program:"contact",target:${targetAlias}},"script")`);
    await tab.waitFor(`window.__omaProbe.events.filter(e => e.phase === "cast_R" && e.kind === "combatDamage").length >= 1`, "R damage", 4000);
    await sleep(550);
    await tab.eval(`window.__omaProbe.phase = "pause"`);
    await sleep(300);

    // 6. Cast D (stride NW dash) -> Cast F (buffer self shield)
    await resetFor(3.1);
    await tab.eval(`window.__omaProbe.phase = "cast_D"`);
    await tab.eval(`${g}.foreignCommand({type:"cast",program:"stride",x:${spot.x - fwd * 0.75},y:${spot.y - 0.55}},"script")`);
    await sleep(850);
    await tab.eval(`window.__omaProbe.phase = "cast_F"`);
    await tab.eval(`${g}.foreignCommand({type:"cast",program:"buffer"},"script")`);
    await sleep(950);
    await tab.eval(`window.__omaProbe.phase = "done"`);

    const probe = await tab.eval<{ events: ProbeEvent[]; frames: ProbeFrame[] }>("({ events: window.__omaProbe.events, frames: window.__omaProbe.frames })");
    const rangedRows = analyzeBasicPhase("ranged", probe.events, probe.frames);
    const meleeRows = analyzeBasicPhase("melee", probe.events, probe.frames);
    const castRows = [
      analyzeCastPhase("cast_W", "sweep", probe.events, probe.frames),
      analyzeCastPhase("cast_E", "ripple", probe.events, probe.frames),
      analyzeCastPhase("cast_R", "contact", probe.events, probe.frames),
      analyzeCastPhase("cast_D", "stride", probe.events, probe.frames),
      analyzeCastPhase("cast_F", "buffer", probe.events, probe.frames),
    ];

    console.log("\n=== OMA RANGED 1..4 ===");
    for (const r of rangedRows) {
      console.log(`  #${r.index} ${r.clip}: rel->dmg=${r.deltaRelToDmgMs}ms (${toF60(r.deltaRelToDmgMs)}) | projRem->dmg=${r.deltaProjRemToDmgMs}ms (${toF60(r.deltaProjRemToDmgMs)}) | lastEdge=${r.projLastEdge}m`);
    }
    console.log("\n=== OMA MELEE 1..3 ===");
    for (const r of meleeRows) {
      console.log(`  #${r.index} ${r.clip}: rel->dmg=${r.deltaRelToDmgMs}ms (${toF60(r.deltaRelToDmgMs)}) | peak->dmg=${r.deltaPeakToDmgMs}ms (${toF60(r.deltaPeakToDmgMs)}) | trail->dmg=${r.deltaTrailToDmgMs}ms (${toF60(r.deltaTrailToDmgMs)}) | maxFwd=${r.maxCaneFwdM}m`);
    }
    console.log("\n=== OMA PROGRAM CASTS (W / E / R / D / F) ===");
    for (const c of castRows) {
      console.log(
        `  ${c.phase} (${c.program}): mark->fx=${c.deltaMarkerToFxMs}ms (${toF60(c.deltaMarkerToFxMs)}) | mark->ev=${c.deltaMarkerToEventMs}ms (${toF60(c.deltaMarkerToEventMs)}) | fx->ev=${c.deltaFxToEventMs}ms (${toF60(c.deltaFxToEventMs)}) | maxFwd=${c.maxCaneFwdM}m / foe=${c.minDistFoeM}m | gap=${c.windupGapMs}ms | earlyBurst=${c.prematureBurstFrames}f | dashIdle=${c.dashIdleFreezeFrames}f leap=${c.dashLeapFrames}f`,
      );
    }

    const outPath = join(OUT, `oma-sync-${TAG}.json`);
    writeFileSync(outPath, JSON.stringify({ tag: TAG, rangedRows, meleeRows, castRows, pageErrors, events: probe.events, serverEvents }, null, 2));
    console.log(`\nWrote ${outPath} (pageErrors=${pageErrors.length}, frames=${probe.frames.length})`);
    if (pageErrors.length > 0) console.error("PAGE ERRORS:", pageErrors);
    return pageErrors.length > 0 ? 1 : 0;
  } finally {
    if (server) await server.close().catch(() => {});
    if (chrome && chrome.exitCode === null) cleanup();
    else if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
  }
}

main().then((c) => process.exit(c)).catch((e) => { console.error(e); cleanup(); process.exit(1); });
