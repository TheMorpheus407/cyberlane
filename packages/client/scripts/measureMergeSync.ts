// Measure per-figure basic-attack (ranged combo + melee combo + HUSH post-dash melee), dash (cast, coil, launch, landing),
// Uplink yaw turn, live bone-tracked trail anchoring, and (for OMA) Program cast sync timings at 60 FPS against the live server.
// Designed to run identically on a baseline (one figure's tree, or the common one) and on the merged
// tree so every metric compares apples-to-apples within 1 frame at 60 FPS (16.7 ms).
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
const FIGURE = process.env.SYNC_FIGURE ?? "oma";
const TAG = process.env.SYNC_TAG ?? "merged";
const OUT = process.env.SYNC_OUT ? resolve(process.env.SYNC_OUT) : join(repo, "tmp", "remote-out", "merge-sync");
const DIST = process.env.SYNC_DIST ? resolve(process.env.SYNC_DIST) : join(repo, "tmp", "merge-sync-dist");
const REBUILD = process.env.SYNC_BUILD !== "0";
const W = 1600;
const H = 900;
const ANGLE = process.env.SYNC_ANGLE ?? "vulkan";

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

/** Waits for the browser's prediction clock `est` to land at a deterministic phase inside the 3-tick command window. */
async function alignCommandWindow(tab: Tab): Promise<void> {
  await tab.eval(`new Promise((resolve) => {
    const g = window.__cyber.game();
    const check = () => {
      const est = g.timeline ? g.timeline.now(performance.now()) : 0;
      const phase = ((est % 3) + 3) % 3;
      if (phase >= 0.25 && phase <= 0.75) { resolve(est); return; }
      requestAnimationFrame(check);
    };
    requestAnimationFrame(check);
  })`);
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
  window.__mergeProbe = state;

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

  // Attack prep & start hooks
  const wrapPrep = (origFn) => (...args) => {
    const [id, targetId, readyIn] = args;
    const fig = g.units.figureOf(id);
    const before = fig?.director?.preparedAttackMarker ?? null;
    origFn(...args);
    if (id === selfId()) {
      const d = fig?.director;
      if (before === null && d?.preparedAttackMarker !== null) {
        logEv("prepAttack", {
          targetId,
          readyIn,
          clip: d.action?.playClip ?? null,
          markAtSec: d.action?.markAt ?? null,
          variant: d?.lastAttackVariant ?? null,
        });
      }
    }
  };
  g.units.prepAttack = wrapPrep(g.units.prepAttack.bind(g.units));
  if (typeof g.units.retimePrepAttack === "function") {
    g.units.retimePrepAttack = wrapPrep(g.units.retimePrepAttack.bind(g.units));
  }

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

  // Cast / dash hooks (guarded for baseline compatibility across fig-halo / next / fig-oma)
  const origSendCast = g.sendCast.bind(g);
  g.sendCast = (slot, info, r, stageIdx, t0) => {
    const n = origSendCast(slot, info, r, stageIdx, t0);
    logEv("sendCast", { n, program: info?.id ?? null, shapeKind: info?.stages?.[stageIdx]?.shape?.kind ?? null });
    return n;
  };

  if (typeof g.units.retimeCast === "function") {
    const origRetimeCast = g.units.retimeCast.bind(g.units);
    g.units.retimeCast = (id, clip, remaining, time, predicted) => {
      origRetimeCast(id, clip, remaining, time, predicted);
      if (id === selfId() && remaining <= 0.004) {
        logEv("castMarker", { clip, remaining });
      }
    };
  }

  if (typeof g.castPred?.releaseRenderSynced === "function") {
    const origReleaseSync = g.castPred.releaseRenderSynced.bind(g.castPred);
    g.castPred.releaseRenderSynced = (n, nowMs) => {
      logEv("castPredRelease", { n });
      return origReleaseSync(n, nowMs);
    };
  }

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
      logEv("directStrikeBeam", { len: args[5] });
    }
    return origStreak(...args);
  };

  const isLiveBoneTrail = (tr) => Boolean(tr && (
    tr.trackBone
    || (tr.figureId === "sudo" && tr.bone === "spring_tail_end")
    || (tr.figureId === "lux" && tr.bone === "socket_hand_r" && tr.sweepMode === "horizontal")
  ));

  if (g.figureFx?.startAttackTrail) {
    const origTrail = g.figureFx.startAttackTrail.bind(g.figureFx);
    g.figureFx.startAttackTrail = (now, unitId, figId, kind, color, ox, oy, dx, dy, initPos, combo) => {
      const res = origTrail(now, unitId, figId, kind, color, ox, oy, dx, dy, initPos, combo);
      if (unitId === selfId()) {
        logEv("trailStart", {
          trailKind: kind,
          combo,
          bornSec: res?.born ?? now,
          trackBone: isLiveBoneTrail(res),
          bone: res?.bone ?? null,
          seeded: Boolean(initPos),
          initPosH: initPos ? Number(initPos.h.toFixed(3)) : null,
        });
      }
      return res;
    };
  }

  const origOnView = g.onView.bind(g);
  let lastLoggedTick = -1;
  g.onView = (msg) => {
    origOnView(msg);
    const v = g.latest;
    if (!v || v.tick === lastLoggedTick) return;
    lastLoggedTick = v.tick;
    const sid = selfId();
    for (const ev of v.events ?? []) {
      if (ev.type === "attack" && ev.attacker === sid) {
        logEv("viewAttackEv", { evTick: ev.tick, target: ev.target });
      }
    }
  };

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

  const origCastPredDraw = g.castPred.draw.bind(g.castPred);
  let lastCastPredShapes = [];
  g.castPred.draw = (est, nowMs, self, units, unitAt, color, out, renderTick) => {
    lastCastPredShapes = [];
    return origCastPredDraw(est, nowMs, self, units, unitAt, color, (shape, style, shot) => {
      lastCastPredShapes.push({ kind: shape.kind, opacity: Number((style.opacity ?? 1).toFixed(2)), progress: style.progress ?? null });
      out(shape, style, shot);
    }, renderTick);
  };

  const origRender = g.renderer.render.bind(g.renderer);
  const tmpBone = g.fxTmp.clone();
  g.renderer.render = (scene, camera) => {
    const res = origRender(scene, camera);
    if (scene !== g.scene) return res;
    if (state.phase !== "init" && state.phase !== "pause" && state.phase !== "done") {
      const sid = selfId();
      const c = clock();
      const vis = g.units.visuals.get(sid);
      const fig = g.units.figureOf(sid);
      const d = fig?.director;
      const act = d?.action;
      const ownPos = g.lastPos.get(sid);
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
      const ownTrail = (g.figureFx?.trails ?? []).find((tr) => tr.active && tr.unitId === sid) ?? null;
      let trailTipErrM = null;
      let trailMaxH = null;
      if (ownTrail && ownTrail.sampleCount > 0) {
        let mh = -Infinity;
        for (let si = 0; si < ownTrail.sampleCount; si++) {
          if (ownTrail.samplesH[si] > mh) mh = ownTrail.samplesH[si];
        }
        trailMaxH = Number(mh.toFixed(3));
        if (ownTrail.bone && g.units.boneWorld(sid, ownTrail.bone, tmpBone)) {
          const last = ownTrail.sampleCount - 1;
          trailTipErrM = Number(Math.hypot(
            tmpBone.x - ownTrail.samplesX[last],
            tmpBone.y - ownTrail.samplesH[last],
            tmpBone.z - ownTrail.samplesY[last],
          ).toFixed(3));
        }
      }
      const tracks = d?.tracks ?? [];
      const dashTracks = tracks.filter((tr) => tr.clip === "dash");
      const topTrack = tracks[tracks.length - 1];
      let clipTime = null;
      if (topTrack && typeof topTrack.time === "function") {
        clipTime = topTrack.time(c.ms / 1000);
      }
      let dashClipTime = null;
      if (dashTracks.length > 0 && typeof dashTracks[dashTracks.length - 1].time === "function") {
        dashClipTime = dashTracks[dashTracks.length - 1].time(c.ms / 1000);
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
        dashTrackCount: dashTracks.length,
        dashClipTime: dashClipTime !== null ? Number(dashClipTime.toFixed(4)) : null,
        ownX: ownPos ? Number(ownPos.x.toFixed(3)) : null,
        ownY: ownPos ? Number(ownPos.y.toFixed(3)) : null,
        yaw: vis ? Number(vis.yaw.toFixed(4)) : null,
        shield: Number((g.latest?.self?.shield ?? 0).toFixed(1)),
        trailSamples: ownTrail ? ownTrail.sampleCount : 0,
        trailTrackBone: isLiveBoneTrail(ownTrail),
        trailTipErrM,
        trailMaxH,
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
  dashTrackCount: number;
  dashClipTime: number | null;
  ownX: number | null;
  ownY: number | null;
  yaw: number | null;
  shield: number;
  trailSamples: number;
  trailTrackBone: boolean;
  trailTipErrM: number | null;
  trailMaxH: number | null;
  predShots: Array<{ uid: number; vis: boolean; hideBolt: boolean; hitTick: number | null; edgeDist: number | null }>;
  castShapes: Array<{ kind: string; opacity: number; progress: number | null }>;
}

const r1 = (v: number | null): number | null => (v === null ? null : Number(v.toFixed(1)));
const r3 = (v: number | null): number | null => (v === null ? null : Number(v.toFixed(3)));

function analyzeBasicPhase(phase: string, events: ProbeEvent[], frames: ProbeFrame[]) {
  const pe = events.filter((e) => e.phase === phase);
  const pf = frames.filter((f) => f.phase === phase);
  const dmgs = pe.filter((e) => e.kind === "combatDamage" && e.sourceKind === "basicAttack");
  const isMelee = phase === "melee" || phase === "dash_melee";
  return dmgs.map((d, i) => {
    const prevDmg = i > 0 ? dmgs[i - 1].ms : -Infinity;
    const evTick = d.evTick as number;
    const viewAtks = pe.filter((e) => e.kind === "viewAttackEv" && (e.evTick as number) <= evTick && (e.evTick as number) >= evTick - 18);
    const srvAtkTick = viewAtks.length > 0 ? (viewAtks.at(-1)!.evTick as number) : null;

    const uid = d.flightUid as number | null;
    const muzzle = uid !== null ? pe.find((e) => e.kind === "predMuzzlePoint" && e.uid === uid) ?? null : null;
    const remEv = uid !== null ? pe.find((e) => e.kind === "predFlightRemoved" && e.uid === uid) ?? null : null;

    const atkStarts = pe.filter((e) => e.kind === "attackStart" && e.ms >= Math.max(prevDmg - 150, d.ms - 700) && e.ms <= d.ms + 40);
    const atk = muzzle
      ? atkStarts.reduce<ProbeEvent | null>((best, cur) => (!best || Math.abs(cur.ms - muzzle.ms) < Math.abs(best.ms - muzzle.ms) ? cur : best), null)
      : (atkStarts.at(-1) ?? null);

    const preps = atk
      ? pe.filter((e) => e.kind === "prepAttack" && e.ms <= atk.ms + 5 && e.ms >= atk.ms - 320)
      : [];
    const prep = preps.at(-1) ?? null;

    const windupStartMs = prep ? prep.ms : (atk ? atk.ms : null);
    const markerMs = atk && typeof atk.markAtSec === "number" ? (atk.markAtSec as number) * 1000 : (atk ? atk.ms : null);

    const anchorMs = markerMs ?? d.ms;
    const trails = pe.filter((e) => e.kind === "trailStart" && e.ms >= anchorMs - 240 && e.ms <= anchorMs + 80);
    const trail = trails.at(-1) ?? null;

    const trailFrames = pf.filter((fr) => fr.ms >= anchorMs - 140 && fr.ms <= d.ms + 180 && fr.trailSamples > 0);
    const trailMaxSamples = trailFrames.reduce((m, fr) => Math.max(m, fr.trailSamples), 0);
    const trailMaxSampleH = trailFrames.reduce<number | null>(
      (m, fr) => (fr.trailMaxH !== null ? (m === null ? fr.trailMaxH : Math.max(m, fr.trailMaxH)) : m),
      null,
    );
    const dmgTrailFr = trailFrames.reduce<ProbeFrame | null>(
      (best, fr) => (!best || Math.abs(fr.ms - d.ms) < Math.abs(best.ms - d.ms) ? fr : best),
      null,
    );

    const visFrames = uid !== null ? pf.filter((fr) => fr.predShots.some((s) => s.uid === uid && s.vis)) : [];
    const projSpawnMs = visFrames.length > 0 ? visFrames[0].ms : null;
    const projLastVisMs = visFrames.length > 0 ? visFrames.at(-1)!.ms : null;
    const projLastEdge = visFrames.length > 0 ? (visFrames.at(-1)!.predShots.find((s) => s.uid === uid)?.edgeDist ?? null) : null;
    const boltHidden = remEv ? Boolean(remEv.hideBolt) : visFrames.length === 0;

    // Effect time: for melee, the slash/whip trail start; for ranged, projectile spawn (or SUDO's whip trail).
    const effectMs = isMelee ? (trail ? trail.ms : null) : (projSpawnMs ?? (trail ? trail.ms : null));
    const hit = pe.find((e) => e.kind === "targetHit" && Math.abs(e.ms - d.ms) <= 35) ?? null;

    return {
      phase,
      index: i + 1,
      clip: (atk?.clip as string | null) ?? null,
      variant: (atk?.variant as number | null) ?? null,
      srvAtkTick,
      srvDmgTick: evTick,
      wuToMarkMs: windupStartMs !== null && markerMs !== null ? r1(markerMs - windupStartMs) : null,
      markToFxMs: markerMs !== null && effectMs !== null ? r1(effectMs - markerMs) : null,
      markToDmgMs: markerMs !== null ? r1(d.ms - markerMs) : null,
      fxToDmgMs: effectMs !== null ? r1(d.ms - effectMs) : null,
      trailToMarkMs: trail && markerMs !== null ? r1(trail.ms - markerMs) : null,
      trailTriggered: trail !== null,
      trailTrackBone: Boolean(trail?.trackBone),
      trailSeeded: Boolean(trail?.seeded),
      trailInitH: (trail?.initPosH as number | null) ?? null,
      trailMaxSamples,
      trailMaxSampleH,
      trailTipErrAtDmgM: dmgTrailFr?.trailTipErrM ?? null,
      projRemToDmgMs: remEv ? r1(d.ms - remEv.ms) : null,
      projLastVisToDmgMs: projLastVisMs !== null ? r1(d.ms - projLastVisMs) : null,
      projLastEdge,
      boltHidden,
      flashToDmgMs: hit ? r1(hit.ms - d.ms) : null,
    };
  });
}

function analyzeDashPhase(events: ProbeEvent[], frames: ProbeFrame[]) {
  const pe = events.filter((e) => e.phase === "dash");
  const pf = frames.filter((f) => f.phase === "dash");
  const sent = pe.find((e) => e.kind === "sendCast" && e.program === "stride") ?? null;
  const fx = pe.find((e) => e.kind === "castFx" && e.castKind === "move") ?? null;
  if (!sent) return null;

  const after = pf.filter((fr) => fr.ms >= sent.ms - 5);
  const startFr = after.find((fr) => fr.ownX !== null && fr.ownY !== null) ?? null;
  const startX = startFr?.ownX ?? 0;
  const startY = startFr?.ownY ?? 0;

  const coilFr = after.find((fr) => fr.ms >= sent.ms && fr.chosen === "dash") ?? null;
  const launchFr = after.find(
    (fr) => fr.ms >= sent.ms && fr.ownX !== null && fr.ownY !== null && Math.hypot(fr.ownX - startX, fr.ownY - startY) > 0.14,
  ) ?? null;
  const launchMs = launchFr?.ms ?? null;

  // Coil frames before physical launch
  const preLaunch = launchMs !== null ? after.filter((fr) => fr.ms >= sent.ms && fr.ms < launchMs) : [];
  const coilMaxClip = preLaunch.reduce<number | null>(
    (m, fr) => (fr.chosen === "dash" && fr.dashClipTime !== null ? (m === null ? fr.dashClipTime : Math.max(m, fr.dashClipTime)) : m),
    null,
  );

  // Landing frame: first frame >= launchMs where dash reaches land marker (>= 0.295) or exits dash
  const postLaunch = launchMs !== null ? after.filter((fr) => fr.ms >= launchMs) : [];
  const landFr = postLaunch.find((fr) => fr.chosen !== "dash" || (fr.dashClipTime !== null && fr.dashClipTime >= 0.295)) ?? null;
  const endFr = postLaunch.find((fr) => fr.ms > (launchMs ?? 0) + 50 && fr.chosen !== "dash") ?? null;

  const checkEnd = (launchMs ?? sent.ms + 280) + 220;
  const span = after.filter((fr) => fr.ms >= sent.ms + 20 && fr.ms <= checkEnd);
  const idleFreezeFrames = span.filter((fr) => fr.chosen === "idle").length;
  const leapFrames = after.filter((fr) => fr.ms >= sent.ms && fr.chosen === "dash" && (fr.dashClipTime ?? 0) >= 0.06).length;
  const maxDashTracks = after.reduce((m, fr) => Math.max(m, fr.dashTrackCount), 0);

  return {
    castMs: r1(sent.ms),
    castToCoilMs: coilFr ? r1(coilFr.ms - sent.ms) : null,
    castToLaunchMs: launchMs !== null ? r1(launchMs - sent.ms) : null,
    castToFxMs: fx ? r1(fx.ms - sent.ms) : null,
    castToLandMs: landFr ? r1(landFr.ms - sent.ms) : null,
    launchToLandMs: launchMs !== null && landFr ? r1(landFr.ms - launchMs) : null,
    castToEndMs: endFr ? r1(endFr.ms - sent.ms) : null,
    coilMaxClipTime: r3(coilMaxClip),
    launchClipTime: r3(launchFr?.dashClipTime ?? null),
    idleFreezeFrames,
    leapFrames,
    maxDashTracks,
  };
}

function analyzeUplinkPhase(frames: ProbeFrame[]) {
  const pf = frames.filter((f) => f.phase === "uplink" && f.yaw !== null);
  const upFrames = pf.filter((f) => f.chosen === "uplink");
  if (upFrames.length < 2) return null;
  const startYaw = upFrames[0].yaw!;
  const endYaw = upFrames.at(-1)!.yaw!;
  const totalDelta = Math.abs(Math.atan2(Math.sin(endYaw - startYaw), Math.cos(endYaw - startYaw)));
  // Find first frame that crosses 80% of the yaw turn toward final uplink heading
  const halfFr = upFrames.find((fr) => {
    const rem = Math.abs(Math.atan2(Math.sin(endYaw - fr.yaw!), Math.cos(endYaw - fr.yaw!)));
    return totalDelta > 0.2 && rem <= totalDelta * 0.2;
  });
  return {
    startYaw: r3(startYaw),
    endYaw: r3(endYaw),
    totalDeg: r1((totalDelta * 180) / Math.PI),
    turn80Ms: halfFr ? r1(halfFr.ms - upFrames[0].ms) : null,
  };
}

function analyzeOmaCast(phase: string, program: string, events: ProbeEvent[], frames: ProbeFrame[]) {
  const pe = events.filter((e) => e.phase === phase);
  const pf = frames.filter((f) => f.phase === phase);
  const sent = pe.find((e) => e.kind === "sendCast" && e.program === program) ?? null;
  const marker = pe.find((e) => e.kind === "castMarker") ?? null;
  const fx = pe.find((e) => e.kind === "castFx") ?? null;
  const predRel = pe.find((e) => e.kind === "castPredRelease") ?? null;
  const beam = pe.find((e) => e.kind === "directStrikeBeam") ?? null;
  const dmg = pe.find((e) => e.kind === "combatDamage" && e.program === program) ?? null;
  let shieldGainMs: number | null = null;
  if (program === "buffer" && sent) {
    const shFr = pf.find((fr) => fr.ms >= sent.ms && fr.shield > 0);
    shieldGainMs = shFr ? r1(shFr.ms) : null;
  }
  const eventMs = dmg ? dmg.ms : shieldGainMs;
  let windupGapMs: number | null = null;
  const burstMs = beam?.ms ?? fx?.ms ?? predRel?.ms ?? null;
  if (sent && burstMs !== null) {
    const preFrames = pf.filter((fr) => fr.ms >= sent.ms + 16 && fr.ms < burstMs - 5);
    const drawn = preFrames.filter((fr) => fr.castShapes.length > 0);
    if (drawn.length > 0) windupGapMs = r1(Math.max(0, burstMs - drawn.at(-1)!.ms - 17));
  }
  let prematureBurstFrames = 0;
  if (sent && marker) {
    prematureBurstFrames = pf.filter(
      (fr) => fr.ms >= sent.ms && fr.ms < marker.ms - 20 && fr.castShapes.some((s) => s.opacity >= 0.7 && s.kind !== "target"),
    ).length;
  }
  return {
    phase,
    program,
    markToFxMs: marker && fx ? r1(fx.ms - marker.ms) : null,
    markToEventMs: marker && eventMs !== null ? r1(eventMs - marker.ms) : null,
    fxToEventMs: fx && eventMs !== null ? r1(eventMs - fx.ms) : null,
    windupGapMs,
    prematureBurstFrames,
  };
}

function analyzeLuxR(events: ProbeEvent[]) {
  const pe = events.filter((e) => e.phase === "cast_R");
  const sent = pe.find((e) => e.kind === "sendCast" && e.program === "contact") ?? null;
  const fx = pe.find((e) => e.kind === "castFx" && e.castKind === "target") ?? null;
  const dmg = pe.find((e) => e.kind === "combatDamage" && e.program === "contact") ?? null;
  return {
    program: "contact",
    castToFxMs: sent && fx ? r1(fx.ms - sent.ms) : null,
    castToDmgMs: sent && dmg ? r1(dmg.ms - sent.ms) : null,
  };
}

async function main(): Promise<number> {
  mkdirSync(OUT, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), `merge-sync-${TAG}-${FIGURE}-`));

  if (REBUILD) {
    console.log(`[${TAG}/${FIGURE}] building client into ${relative(repo, DIST)} ...`);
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
      const n = document.querySelector('.lobby-name'); if (n) { n.value = '${FIGURE.toUpperCase()}'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
      document.querySelector('.lobby-create')?.click();
    })()`);
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 15000);
    activeRoomCode = await tab.eval<string>("window.__cyber.room?.code ?? ''");
    await sleep(200);
    await tab.eval(`document.querySelector('.figure-tile[data-figure="${FIGURE}"]')?.click()`);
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
    const wantIds = FIGURE === "oma"
      ? ["needle", "sweep", "ripple", "contact", "stride", "buffer"]
      : ["needle", "sweep", "ripple", "contact", "stride", "pulse"];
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
      for (const e of [selfE(m), foeE(m)]) e.hp = e.maxHp = 15000;
      for (const r of info.roster) {
        if (r.seat === info.seat || r.seat === enemySeat) continue;
        const oe = getEntity(m.world, m.world.players[r.seat].entityId);
        if (oe) {
          oe.atkReadyTick = m.world.tick + 5000;
          put(oe, side(180), 28.7);
        }
      }
      put(selfE(m), spot.x, spot.y);
      put(foeE(m), spot.x + fwd * 4.85, spot.y + 0.08);
      foeE(m).atkReadyTick = m.world.tick + 5000;
      for (let i = 0; i < 4; i++) {
        createDrone(m.ctx, m.world, selfE(m).team === 0 ? 0 : 1, 0, i < 2 ? "melee" : "ranged", spot.x - fwd * (2.6 + i * 0.9), spot.y - 3.0);
      }
    });
    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 1.9}, ${spot.y}, 24, false)`);
    await tab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      const me = a.figures.find(f => f.seat === ${g}.match.seat);
      return me && me.figure === '${FIGURE}' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
    })()`, "figures ready", 45000);
    await sleep(1800);

    await tab.eval(`(${INSTALL_PROBE})(${enemySeat})`);
    const targetAlias = await stage("target alias", (m) => foeE(m).alias[selfE(m).team === 0 ? 0 : 1]);
    const foe = () => tab.eval<{ x: number; y: number }>(`${g}.assetDebug().figures.find(f => f.seat === ${enemySeat})`);

    const resetFor = async (dist: number) => {
      await stage(`reset dist=${dist}`, (m) => {
        const me = selfE(m);
        const fo = foeE(m);
        me.hp = me.maxHp = 15000;
        fo.hp = fo.maxHp = 15000;
        me.targetId = 0;
        fo.targetId = 0;
        fo.atkReadyTick = m.world.tick + 5000;
        me.atkReadyTick = Math.max(me.atkReadyTick, m.world.tick + 12);
        put(me, spot.x, spot.y);
        put(fo, spot.x + fwd * dist, spot.y + 0.08);
        for (const ps of m.world.players[info.seat].programs) {
          ps.charges = ps.prog.maxCharges;
          ps.fill = 0;
        }
      });
      await sleep(360);
    };

    // 1. RANGED 1..4 (full 3-step combo + wrap)
    await alignCommandWindow(tab);
    await tab.eval(`window.__mergeProbe.phase = "ranged"`);
    await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
    await tab.waitFor(`window.__mergeProbe.events.filter(e => e.phase === "ranged" && e.kind === "combatDamage").length >= 4`, "4 ranged hits", 9000);
    await sleep(260);
    await pressKey(tab, "KeyS", "s", 83);
    await tab.eval(`window.__mergeProbe.phase = "pause"`);
    await sleep(450);

    // 2. MELEE 1..3 (full 2-step combo + wrap at 1.35 m)
    await resetFor(1.35);
    await alignCommandWindow(tab);
    await tab.eval(`window.__mergeProbe.phase = "melee"`);
    await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
    await tab.waitFor(`window.__mergeProbe.events.filter(e => e.phase === "melee" && e.kind === "combatDamage").length >= 3`, "3 melee hits", 9000);
    await sleep(260);
    await pressKey(tab, "KeyS", "s", 83);
    await tab.eval(`window.__mergeProbe.phase = "pause"`);
    await sleep(450);

    // 3. DASH (`stride` NW dash — measures cast, coil, launch, FX, landing, end, idleFreeze, leapFrames, track count)
    await resetFor(3.2);
    await alignCommandWindow(tab);
    await tab.eval(`window.__mergeProbe.phase = "dash"`);
    await tab.eval(`${g}.foreignCommand({type:"cast",program:"stride",x:${spot.x - fwd * 0.75},y:${spot.y - 0.55}},"script")`);
    await sleep(1050);
    await tab.eval(`window.__mergeProbe.phase = "pause"`);
    await sleep(300);

    // 4. OMA extra Program casts (W / E / R / F) to confirm zero regression on OMA's cast sync
    if (FIGURE === "oma") {
      await resetFor(1.38);
      let f = await foe();
      await alignCommandWindow(tab);
      await tab.eval(`window.__mergeProbe.phase = "cast_W"`);
      await tab.eval(`${g}.foreignCommand({type:"cast",program:"sweep",x:${f.x},y:${f.y}},"script")`);
      await tab.waitFor(`window.__mergeProbe.events.filter(e => e.phase === "cast_W" && e.kind === "combatDamage").length >= 1`, "W damage", 4000);
      await sleep(500);
      await tab.eval(`window.__mergeProbe.phase = "pause"`);
      await sleep(250);

      await resetFor(3.0);
      f = await foe();
      await alignCommandWindow(tab);
      await tab.eval(`window.__mergeProbe.phase = "cast_E"`);
      await tab.eval(`${g}.foreignCommand({type:"cast",program:"ripple",x:${f.x},y:${f.y}},"script")`);
      await tab.waitFor(`window.__mergeProbe.events.filter(e => e.phase === "cast_E" && e.kind === "combatDamage").length >= 1`, "E damage", 4000);
      await sleep(500);
      await tab.eval(`window.__mergeProbe.phase = "pause"`);
      await sleep(250);

      await resetFor(1.35);
      await alignCommandWindow(tab);
      await tab.eval(`window.__mergeProbe.phase = "cast_R"`);
      await tab.eval(`${g}.foreignCommand({type:"cast",program:"contact",target:${targetAlias}},"script")`);
      await tab.waitFor(`window.__mergeProbe.events.filter(e => e.phase === "cast_R" && e.kind === "combatDamage").length >= 1`, "R damage", 4000);
      await sleep(500);
      await tab.eval(`window.__mergeProbe.phase = "pause"`);
      await sleep(250);

      await resetFor(3.1);
      await alignCommandWindow(tab);
      await tab.eval(`window.__mergeProbe.phase = "cast_F"`);
      await tab.eval(`${g}.foreignCommand({type:"cast",program:"buffer"},"script")`);
      await sleep(850);
      await tab.eval(`window.__mergeProbe.phase = "pause"`);
      await sleep(250);
    }

    // 4b. HUSH post-dash close-range melee combo (D Dash -> 3-hit melee combo: attack_melee, attack_melee_2, attack_melee)
    if (FIGURE === "hush") {
      await resetFor(4.5);
      const f = await foe();
      await alignCommandWindow(tab);
      await tab.eval(`window.__mergeProbe.phase = "dash_melee"`);
      await tab.eval(`${g}.foreignCommand({type:"cast",program:"stride",x:${f.x - fwd * 1.45},y:${f.y}},"script")`);
      await sleep(780);
      await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
      await tab.waitFor(`window.__mergeProbe.events.filter(e => e.phase === "dash_melee" && e.kind === "combatDamage").length >= 3`, "3 post-dash melee hits", 9000);
      await sleep(260);
      await pressKey(tab, "KeyS", "s", 83);
      await tab.eval(`window.__mergeProbe.phase = "pause"`);
      await sleep(350);
    }

    // 4c. LUX R targeted cast (`contact`): cast to effect to damage
    if (FIGURE === "lux") {
      await resetFor(2.8);
      await alignCommandWindow(tab);
      await tab.eval(`window.__mergeProbe.phase = "cast_R"`);
      await tab.eval(`${g}.foreignCommand({type:"cast",program:"contact",target:${targetAlias}},"script")`);
      await tab.waitFor(`window.__mergeProbe.events.filter(e => e.phase === "cast_R" && e.kind === "combatDamage").length >= 1`, "LUX R damage", 4000);
      await sleep(500);
      await tab.eval(`window.__mergeProbe.phase = "pause"`);
      await sleep(250);
    }

    // 5. UPLINK yaw turn check (facing East -> press B -> turns toward Team A base NW)
    await resetFor(8.0);
    await tab.eval(`${g}.units.face(${g}.latest.self.id, ${spot.x + fwd * 8}, ${spot.y}, true)`);
    await sleep(100);
    await tab.eval(`window.__mergeProbe.phase = "uplink"`);
    await pressKey(tab, "KeyB", "b", 66);
    await sleep(900);
    await tab.eval(`window.__mergeProbe.phase = "done"`);

    const probe = await tab.eval<{ events: ProbeEvent[]; frames: ProbeFrame[] }>("({ events: window.__mergeProbe.events, frames: window.__mergeProbe.frames })");
    const ranged = analyzeBasicPhase("ranged", probe.events, probe.frames);
    const melee = analyzeBasicPhase("melee", probe.events, probe.frames);
    const dashMelee = FIGURE === "hush" ? analyzeBasicPhase("dash_melee", probe.events, probe.frames) : [];
    const dash = analyzeDashPhase(probe.events, probe.frames);
    const uplink = analyzeUplinkPhase(probe.frames);
    const omaCasts = FIGURE === "oma"
      ? [
          analyzeOmaCast("cast_W", "sweep", probe.events, probe.frames),
          analyzeOmaCast("cast_E", "ripple", probe.events, probe.frames),
          analyzeOmaCast("cast_R", "contact", probe.events, probe.frames),
          analyzeOmaCast("cast_F", "buffer", probe.events, probe.frames),
        ]
      : [];
    const luxR = FIGURE === "lux" ? analyzeLuxR(probe.events) : null;

    console.log(`\n=== [${TAG}] ${FIGURE.toUpperCase()} RANGED 1..4 ===`);
    for (const r of ranged) {
      console.log(`  #${r.index} ${r.clip}: wu->mark=${r.wuToMarkMs}ms | mark->fx=${r.markToFxMs}ms | mark->dmg=${r.markToDmgMs}ms | fx->dmg=${r.fxToDmgMs}ms | rem->dmg=${r.projRemToDmgMs}ms | trail=${r.trailTriggered}`);
    }
    console.log(`=== [${TAG}] ${FIGURE.toUpperCase()} MELEE 1..3 ===`);
    for (const r of melee) {
      const tb = r.trailTrackBone ? ` | trackBone=true seeded=${r.trailSeeded} initH=${r.trailInitH}m maxH=${r.trailMaxSampleH}m samples=${r.trailMaxSamples} tipErr=${r.trailTipErrAtDmgM}m` : "";
      console.log(`  #${r.index} ${r.clip}: wu->mark=${r.wuToMarkMs}ms | mark->fx=${r.markToFxMs}ms | mark->dmg=${r.markToDmgMs}ms | fx->dmg=${r.fxToDmgMs}ms | boltHidden=${r.boltHidden}${tb}`);
    }
    if (dashMelee.length > 0) {
      console.log(`=== [${TAG}] ${FIGURE.toUpperCase()} DASH->MELEE 1..3 ===`);
      for (const r of dashMelee) {
        const tb = r.trailTrackBone ? ` | trackBone=true seeded=${r.trailSeeded} initH=${r.trailInitH}m maxH=${r.trailMaxSampleH}m samples=${r.trailMaxSamples} tipErr=${r.trailTipErrAtDmgM}m` : "";
        console.log(`  #${r.index} ${r.clip}: wu->mark=${r.wuToMarkMs}ms | mark->fx=${r.markToFxMs}ms | mark->dmg=${r.markToDmgMs}ms | fx->dmg=${r.fxToDmgMs}ms | boltHidden=${r.boltHidden}${tb}`);
      }
    }
    console.log(`=== [${TAG}] ${FIGURE.toUpperCase()} DASH ===`);
    console.log(" ", JSON.stringify(dash));
    console.log(`=== [${TAG}] ${FIGURE.toUpperCase()} UPLINK ===`);
    console.log(" ", JSON.stringify(uplink));
    if (omaCasts.length > 0) {
      console.log(`=== [${TAG}] OMA CASTS ===`);
      for (const c of omaCasts) console.log(" ", JSON.stringify(c));
    }
    if (luxR) {
      console.log(`=== [${TAG}] LUX R ===`);
      console.log(" ", JSON.stringify(luxR));
    }

    const outPath = join(OUT, `${TAG}-${FIGURE}.json`);
    writeFileSync(outPath, JSON.stringify({ tag: TAG, figure: FIGURE, ranged, melee, dashMelee, dash, uplink, omaCasts, luxR, pageErrors }, null, 2));
    console.log(`Wrote ${outPath} (pageErrors=${pageErrors.length}, frames=${probe.frames.length})`);
    if (pageErrors.length > 0) console.error("PAGE ERRORS:", pageErrors);
    return pageErrors.length > 0 ? 1 : 0;
  } finally {
    if (server) await server.close().catch(() => {});
    if (chrome && chrome.exitCode === null) cleanup();
    else if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
  }
}

main().then((c) => process.exit(c)).catch((e) => { console.error(e); cleanup(); process.exit(1); });
