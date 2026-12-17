// Measure exact per-attack timing of SUDO basic attacks (ranged 1..6 and melee 1..3)
// across client builds: wind-up start, tail forward snap / release marker, whip trail,
// projectile spawn, projectile arrival/removal, target flash, and damage number pop.
import type { ChildProcess } from "node:child_process";
import { cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, relative, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { commitBuild, createDrone, getEntity, grantCredits, submitCommand } from "@cyberlane/sim";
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
const TAG = process.env.SYNC_TAG ?? "head";
const FIGURE = process.env.SYNC_FIGURE ?? "sudo";
const STRIKE_LOW = process.env.SYNC_MELEE_STRIKE === "low";
const OUT = process.env.SYNC_OUT ? resolve(process.env.SYNC_OUT) : join(repo, "tmp", "remote-out", "sudo-sync-measure");
const DIST = process.env.SYNC_DIST ? resolve(process.env.SYNC_DIST) : join(repo, "tmp", "measure-sync-dist");
const REBUILD = process.env.SYNC_BUILD !== "0";
const W = 1600;
const H = 900;
const ANGLE = process.env.V4_ANGLE ?? "gl";

type Job = { fn: (m: StageMatch) => unknown; resolve: (v: unknown) => void; reject: (e: unknown) => void };
const jobs: Job[] = [];
let activeRoomCode = "";
let observerSeat = -1;
const serverEvents: Array<Record<string, unknown>> = [];

const hook = (room: { code?: string }, match: StageMatch): void => {
  if (activeRoomCode && room?.code && room.code !== activeRoomCode) return;
  if (observerSeat >= 0) {
    for (const e of match.world.events) {
      if (e.type === "damage" && e.instance.attackerSeat === observerSeat && e.instance.sourceKind === "basicAttack") {
        serverEvents.push({ type: "damage", tick: e.tick, targetId: e.targetId, amount: e.amount, sourceKind: e.instance.sourceKind });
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

async function mouse(tab: Tab, type: "mousePressed" | "mouseReleased" | "mouseMoved", x: number, y: number, button: "left" | "right" | "none" = "none"): Promise<void> {
  await tab.send("Input.dispatchMouseEvent", {
    type,
    x,
    y,
    button,
    buttons: button === "left" ? 1 : button === "right" ? 2 : 0,
    clickCount: type === "mouseMoved" ? 0 : 1,
  });
}

async function clickAt(tab: Tab, x: number, y: number, button: "left" | "right" = "left"): Promise<void> {
  await mouse(tab, "mouseMoved", x, y, "none");
  await mouse(tab, "mousePressed", x, y, button);
  await mouse(tab, "mouseReleased", x, y, button);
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

const INSTALL_PROBE = `((foeSeat, boneName) => {
  const g = window.__cyber.game();
  const state = {
    phase: "init",
    events: [],
    frames: [],
    frameIdx: 0,
    nextShotUid: 1,
  };
  window.__syncProbe = state;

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
      readyIn: g.latest?.self?.attackReadyIn ?? null,
    };
  };
  const logEv = (kind, data) => {
    state.events.push({ phase: state.phase, kind, ...clock(), ...data });
  };

  // Assign stable uid to every AttackPred flight
  const tagShots = () => {
    const shots = g.attackPred?.shots ?? [];
    for (const s of shots) {
      if (!s.__uid) s.__uid = state.nextShotUid++;
    }
  };

  // Hook units.prepAttack and units.retimePrepAttack
  const wrapPrep = (origFn) => (...args) => {
    const [id, targetId, readyIn] = args;
    const fig = g.units.figureOf(id);
    const beforeMark = fig?.director?.preparedAttackMarker ?? null;
    origFn(...args);
    if (id === selfId()) {
      const d = fig?.director;
      const afterMark = d?.preparedAttackMarker ?? null;
      if (beforeMark === null && afterMark !== null) {
        const act = d?.action;
        logEv("prepAttack", {
          targetId,
          readyIn,
          clip: act?.clip ?? null,
          playClip: act?.playClip ?? null,
          startSec: act?.start ?? null,
          markAtSec: act?.markAt ?? null,
          endSec: act?.end ?? null,
          rate: act?.rate ?? null,
          variant: d?.lastAttackVariant ?? null,
        });
      }
    }
  };
  g.units.prepAttack = wrapPrep(g.units.prepAttack.bind(g.units));
  if (g.units.retimePrepAttack) {
    g.units.retimePrepAttack = wrapPrep(g.units.retimePrepAttack.bind(g.units));
  }

  // Hook units.attackStart
  const origAtkStart = g.units.attackStart.bind(g.units);
  g.units.attackStart = (...args) => {
    const [id, targetId, predicted] = args;
    const fig = g.units.figureOf(id);
    const d = fig?.director;
    const preppedBefore = Boolean(d?.action?.prepped);
    const markBefore = d?.action?.markAt ?? null;
    origAtkStart(...args);
    if (id === selfId()) {
      const act = d?.action;
      logEv("attackStart", {
        targetId,
        predicted: Boolean(predicted),
        preppedBefore,
        markBeforeSec: markBefore,
        clip: act?.clip ?? null,
        playClip: act?.playClip ?? null,
        startSec: act?.start ?? null,
        t0: act?.t0 ?? null,
        markAtSec: act?.markAt ?? null,
        endSec: act?.end ?? null,
        variant: d?.lastAttackVariant ?? null,
      });
    }
  };

  // Hook figureFx.startAttackTrail
  if (g.figureFx?.startAttackTrail) {
    const origTrail = g.figureFx.startAttackTrail.bind(g.figureFx);
    g.figureFx.startAttackTrail = (now, unitId, figId, kind, color, ox, oy, dx, dy, initPos, combo) => {
      const res = origTrail(now, unitId, figId, kind, color, ox, oy, dx, dy, initPos, combo);
      if (unitId === selfId()) {
        logEv("trailStart", { trailKind: kind, combo, bornSec: res?.born ?? now, life: res?.life ?? null, hasInitPos: Boolean(initPos) });
      }
      return res;
    };
  }

  // Hook onView to log server attack & damage events as they arrive from the server
  const origOnView = g.onView.bind(g);
  let lastLoggedViewTick = -1;
  g.onView = (msg) => {
    origOnView(msg);
    const v = g.latest;
    if (!v || v.tick === lastLoggedViewTick) return;
    lastLoggedViewTick = v.tick;
    const sid = selfId();
    for (const ev of v.events ?? []) {
      if (ev.type === "attack" && ev.attacker === sid) {
        logEv("viewAttackEv", { viewTick: v.tick, evTick: ev.tick, target: ev.target });
      } else if (ev.type === "damage" && ev.attacker === sid && ev.sourceKind === "basicAttack") {
        logEv("viewDamageEv", { viewTick: v.tick, evTick: ev.tick, target: ev.target, amount: ev.amount });
      }
    }
  };

  // Hook attackPred methods
  const origUpdate = g.attackPred.update.bind(g.attackPred);
  const trackedShots = new Map();
  g.attackPred.update = (now, est, p, at, alive, render) => {
    const before = new Set(g.attackPred.shots);
    const fired = origUpdate(now, est, p, at, alive, render);
    tagShots();
    const after = new Set(g.attackPred.shots);
    for (const s of after) {
      if (!before.has(s)) {
        const t = at(s.target);
        const dist = t ? Math.hypot(t.x - p.x, t.y - p.y) : null;
        trackedShots.set(s.__uid, { target: s.target, firedTick: s.firedTick, lastDist: dist });
        logEv("predFlightNew", {
          uid: s.__uid,
          target: s.target,
          firedTick: s.firedTick,
          estimateHit: s.estimateHit,
          dist,
          readyTickAfter: g.attackPred.readyTick,
          cooldown: g.attackPred.cooldown,
        });
      }
    }
    for (const s of before) {
      if (!after.has(s)) {
        const t = g.lastPos.get(s.target);
        const dist = t ? Math.hypot(t.x - s.x, t.y - s.y) : null;
        logEv("predFlightRemoved", {
          uid: s.__uid,
          target: s.target,
          firedTick: s.firedTick,
          launchTick: s.launchTick,
          hitTick: s.hitTick,
          estimateHit: s.estimateHit,
          withdrawn: s.withdrawn,
          awaitingMuzzle: Boolean(s.awaitingMuzzle),
          hideBolt: Boolean(s.hideBolt),
          travel: s.travel,
          distToTargetCenter: dist,
          distToTargetEdge: dist !== null && t ? dist - t.radius : null,
        });
        trackedShots.delete(s.__uid);
      }
    }
    return fired;
  };

  const origConfirm = g.attackPred.confirm.bind(g.attackPred);
  g.attackPred.confirm = (target, tick) => {
    const ok = origConfirm(target, tick);
    tagShots();
    if (ok) {
      const s = g.attackPred.shots.find((x) => x.launchTick === tick && (target === null || x.target === target));
      logEv("predConfirm", { uid: s?.__uid ?? null, target, launchTick: tick, firedTick: s?.firedTick ?? null, estimateHit: s?.estimateHit ?? null });
    } else {
      logEv("predConfirmMiss", { target, tick });
    }
    return ok;
  };

  const origSchedHit = g.attackPred.scheduleHit.bind(g.attackPred);
  g.attackPred.scheduleHit = (target, tick) => {
    origSchedHit(target, tick);
    tagShots();
    const s = g.attackPred.shots.find((x) => x.target === target && x.hitTick === tick);
    logEv("predScheduleHit", { uid: s?.__uid ?? null, target, hitTick: tick, launchTick: s?.launchTick ?? null, firedTick: s?.firedTick ?? null });
  };

  const origMuzzle = g.attackPred.muzzlePoint.bind(g.attackPred);
  g.attackPred.muzzlePoint = (...args) => {
    const s = origMuzzle(...args);
    tagShots();
    if (!s) return s;
    const t = g.lastPos.get(s.target);
    const dist = t ? Math.hypot(t.x - s.x, t.y - s.y) : null;
    logEv("predMuzzlePoint", {
      uid: s.__uid,
      target: s.target,
      firedTick: s.firedTick,
      launchTick: s.launchTick,
      hitTick: s.hitTick,
      estimateHit: s.estimateHit,
      distToTarget: dist,
      x: s.x,
      y: s.y,
      h: s.h,
    });
    return s;
  };

  // Hook combat.damage
  const origDamage = g.combat.damage.bind(g.combat);
  g.combat.damage = (ev, target, source, self, shape, flight, now, rig, displayed) => {
    if (ev.attacker === selfId() && ev.sourceKind === "basicAttack") {
      logEv("combatDamage", {
        evTick: ev.tick,
        target: ev.target,
        amount: ev.amount,
        displayed: displayed ?? ev.amount,
        hasFlight: Boolean(flight),
        flightUid: flight?.__uid ?? null,
        flightHitTick: flight?.hitTick ?? null,
      });
    }
    return origDamage(ev, target, source, self, shape, flight, now, rig, displayed);
  };

  // Hook units.hit
  const origHit = g.units.hit.bind(g.units);
  g.units.hit = (id, impact, dx, dy, color) => {
    if (id === foeId()) {
      logEv("targetHit", { target: id, heavy: Boolean(impact?.heavy), flash: impact?.flash ?? null, hold: impact?.hold ?? null });
    }
    return origHit(id, impact, dx, dy, color);
  };

  // Hook combat.numbers.model.add
  const origNumAdd = g.combat.numbers.model.add.bind(g.combat.numbers.model);
  g.combat.numbers.model.add = (receipt, now) => {
    if (receipt.target === foeId() && receipt.source === selfId()) {
      logEv("damageNumberAdd", { target: receipt.target, amount: receipt.amount, numKind: receipt.kind, priority: receipt.priority });
    }
    return origNumAdd(receipt, now);
  };

  // Hook renderer.render to capture exact post-update state of every world frame!
  const origRender = g.renderer.render.bind(g.renderer);
  const tmpV = g.fxTmp.clone();
  g.renderer.render = (scene, camera) => {
    const res = origRender(scene, camera);
    if (scene !== g.scene) return res;
    if (state.phase === "ranged" || state.phase === "melee" || state.phase === "melee_click") {
      const sid = selfId();
      const fid = foeId();
      const c = clock();
      const fig = g.units.figureOf(sid);
      const d = fig?.director;
      const act = d?.action;
      const ownPos = g.lastPos.get(sid);
      const foePos = g.lastPos.get(fid);
      let boneFwd = null, boneH = null;
      if (ownPos && foePos && g.units.boneWorld(sid, boneName, tmpV)) {
        const dx = foePos.x - ownPos.x, dy = foePos.y - ownPos.y;
        const len = Math.hypot(dx, dy) || 1;
        boneFwd = ((tmpV.x - ownPos.x) * dx + (tmpV.z - ownPos.y) * dy) / len;
        boneH = tmpV.y;
      }
      tagShots();
      const predShots = (g.attackPred?.shots ?? []).map((s) => {
        const t = g.lastPos.get(s.target);
        const dist = t ? Math.hypot(t.x - s.x, t.y - s.y) : null;
        return {
          uid: s.__uid,
          target: s.target,
          vis: !s.awaitingMuzzle && !s.hideBolt && s.withdrawn === null,
          awaitingMuzzle: Boolean(s.awaitingMuzzle),
          hideBolt: Boolean(s.hideBolt),
          withdrawn: s.withdrawn !== null,
          firedTick: s.firedTick,
          launchTick: s.launchTick,
          hitTick: s.hitTick,
          estimateHit: s.estimateHit,
          dist: dist !== null ? Number(dist.toFixed(3)) : null,
          edgeDist: dist !== null && t ? Number((dist - t.radius).toFixed(3)) : null,
          travel: Number((s.travel ?? 0).toFixed(3)),
        };
      });
      const srvProjs = [];
      for (const [vid, vis] of g.units.visuals) {
        if (vis.key === "projectile" && vis.e.sourceId === sid && vis.e.subtype === "basic") {
          const dist = foePos ? Math.hypot(foePos.x - vis.group.position.x, foePos.y - vis.group.position.z) : null;
          srvProjs.push({
            id: vid,
            vis: vis.group.visible && vis.body.visible,
            dist: dist !== null ? Number(dist.toFixed(3)) : null,
            edgeDist: dist !== null && foePos ? Number((dist - foePos.radius).toFixed(3)) : null,
          });
        }
      }
      const foeVis = g.units.visuals.get(fid);
      const foeFlash = foeVis ? Number((foeVis.contact?.light?.value ?? 0).toFixed(3)) : 0;
      const foeHitFlash = foeVis?.figure ? Number((foeVis.figure.director.hitFlash(c.ms / 1000) ?? 0).toFixed(3)) : 0;
      const trails = (g.figureFx?.trails ?? [])
        .filter((tr) => tr.active && tr.unitId === sid)
        .map((tr) => ({
          bone: tr.bone,
          bornSec: Number(tr.born.toFixed(4)),
          age: Number(((c.ms / 1000 - tr.born) / Math.max(0.01, tr.life)).toFixed(3)),
          samples: tr.sampleCount,
          drawn: tr.figureId !== "sudo" ? tr.sampleCount >= 2 : tr.sampleCount >= 3,
        }));
      let clipTime = null;
      if (act) {
        const nowSec = c.ms / 1000;
        clipTime = nowSec < act.start ? act.t0 : nowSec < act.markAt ? Math.min(act.mark, act.t0 + (nowSec - act.start) * act.rate) : act.mark + (nowSec - act.markAt);
      }
      state.frames.push({
        f: state.frameIdx++,
        phase: state.phase,
        ms: Number(c.ms.toFixed(2)),
        est: Number(c.est.toFixed(3)),
        rt: Number(c.renderTick.toFixed(3)),
        lt: c.latestTick,
        rin: c.readyIn,
        chosen: d?.chosen ?? null,
        clip: act?.playClip ?? null,
        clipTime: clipTime !== null ? Number(clipTime.toFixed(4)) : null,
        mark: act?.mark ?? null,
        markAtMs: act ? Number((act.markAt * 1000).toFixed(2)) : null,
        prepped: Boolean(act?.prepped),
        variant: d?.lastAttackVariant ?? null,
        boneFwd: boneFwd !== null ? Number(boneFwd.toFixed(3)) : null,
        boneH: boneH !== null ? Number(boneH.toFixed(3)) : null,
        predShots,
        srvProjs,
        trails,
        foeFlash,
        foeHitFlash,
        distToFoe: ownPos && foePos ? Number(Math.hypot(foePos.x - ownPos.x, foePos.y - ownPos.y).toFixed(3)) : null,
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
  latestTick: number;
  [key: string]: unknown;
}

interface ProbeFrame {
  f: number;
  phase: string;
  ms: number;
  est: number;
  rt: number;
  lt: number;
  rin: number | null;
  chosen: string | null;
  clip: string | null;
  clipTime: number | null;
  mark: number | null;
  markAtMs: number | null;
  prepped: boolean;
  variant: number | null;
  boneFwd: number | null;
  boneH: number | null;
  predShots: Array<{
    uid: number;
    target: number;
    vis: boolean;
    awaitingMuzzle: boolean;
    hideBolt: boolean;
    withdrawn: boolean;
    firedTick: number;
    launchTick: number | null;
    hitTick: number | null;
    estimateHit: number;
    dist: number | null;
    edgeDist: number | null;
    travel: number;
  }>;
  srvProjs: Array<{ id: number; vis: boolean; dist: number | null; edgeDist: number | null }>;
  trails: Array<{ bone: string; bornSec: number; age: number; samples: number; drawn: boolean }>;
  foeFlash: number;
  foeHitFlash: number;
  distToFoe: number | null;
}

interface AttackRow {
  phase: string;
  index: number;
  clip: string | null;
  variant: number | null;
  serverAttackTick: number | null;
  serverDamageTick: number | null;
  windupStartMs: number | null;
  releaseMarkerMs: number | null;
  attackStartMs: number | null;
  tailSnapPeakMs: number | null;
  trailStartMs: number | null;
  trailFirstVisMs: number | null;
  trailLastVisMs: number | null;
  projSpawnMs: number | null;
  projLastVisMs: number | null;
  projLastEdgeDist: number | null;
  projRemovedMs: number | null;
  projSource: string;
  damageMs: number | null;
  flashMs: number | null;
  numberMs: number | null;
  deltaSnapToDamageMs: number | null;
  deltaReleaseToDamageMs: number | null;
  deltaProjEndToDamageMs: number | null;
  deltaProjLastVisToDamageMs: number | null;
}

function analyzePhase(
  phase: string,
  events: ProbeEvent[],
  frames: ProbeFrame[],
  srvEvs: Array<Record<string, unknown>>,
): AttackRow[] {
  const pe = events.filter((e) => e.phase === phase);
  const pf = frames.filter((f) => f.phase === phase);
  const dmgs = pe.filter((e) => e.kind === "combatDamage");
  const rows: AttackRow[] = [];

  for (let i = 0; i < dmgs.length; i++) {
    const d = dmgs[i];
    const prevDmgMs = i > 0 ? dmgs[i - 1].ms : -Infinity;
    const winStart = Math.max(prevDmgMs - 300, d.ms - 950);
    const winEnd = d.ms + 120;
    const evTick = d.evTick as number;

    // Match server attack/damage events from view events
    const viewDmg = pe.find((e) => e.kind === "viewDamageEv" && e.evTick === evTick) ?? null;
    const viewAtks = pe.filter((e) => e.kind === "viewAttackEv" && (e.evTick as number) <= evTick && (e.evTick as number) >= evTick - 18);
    const srvAtk = viewAtks.length > 0 ? viewAtks[viewAtks.length - 1] : null;
    const srvDmg = viewDmg ?? srvEvs.find((se) => se.type === "damage" && se.tick === evTick) ?? null;

    // Match predicted flight by hitTick or uid
    const flightUid = (d.flightUid as number | null) ?? (pe.find((e) => e.kind === "predScheduleHit" && e.hitTick === evTick)?.uid as number | null) ?? null;
    const predMuzzle = flightUid !== null ? pe.find((e) => e.kind === "predMuzzlePoint" && e.uid === flightUid) : null;
    const predRem = flightUid !== null ? pe.find((e) => e.kind === "predFlightRemoved" && e.uid === flightUid) : null;

    // Find attackStart closest before damage (within [winStart, d.ms + 40])
    const atkStarts = pe.filter((e) => e.kind === "attackStart" && e.ms >= Math.max(prevDmgMs - 150, d.ms - 750) && e.ms <= d.ms + 40);
    // If multiple attackStarts in window, prefer the one nearest to predMuzzle or predNew or last one before d.ms
    let atkStart: ProbeEvent | null = null;
    if (predMuzzle) {
      atkStart = atkStarts.reduce<ProbeEvent | null>((best, cur) => (!best || Math.abs(cur.ms - predMuzzle.ms) < Math.abs(best.ms - predMuzzle.ms) ? cur : best), null);
    } else if (atkStarts.length > 0) {
      atkStart = atkStarts[atkStarts.length - 1];
    }

    // Find prepAttack associated with this attackStart
    let prep: ProbeEvent | null = null;
    if (atkStart) {
      const preps = pe.filter((e) => e.kind === "prepAttack" && e.ms <= atkStart.ms + 5 && e.ms >= atkStart.ms - 320);
      prep = preps.length > 0 ? preps[preps.length - 1] : null;
    }

    const windupStartMs = prep ? prep.ms : atkStart ? atkStart.ms : null;
    const releaseMarkerMs = atkStart && typeof atkStart.markAtSec === "number" ? (atkStart.markAtSec as number) * 1000 : atkStart ? atkStart.ms : null;

    // Physical tail forward snap peak near releaseMarkerMs
    let tailSnapPeakMs: number | null = null;
    if (releaseMarkerMs !== null) {
      const nearFrames = pf.filter((fr) => fr.ms >= releaseMarkerMs - 120 && fr.ms <= releaseMarkerMs + 160 && fr.boneFwd !== null);
      if (nearFrames.length > 0) {
        // A whip or thrust strikes at its furthest reach; a downward chop (SYNC_MELEE_STRIKE=low) at its lowest point.
        const chop = STRIKE_LOW && String(atkStart?.clip ?? "").includes("melee");
        const reach = (fr: (typeof nearFrames)[number]): number => (chop ? -(fr.boneH ?? 0) : (fr.boneFwd as number));
        let best = nearFrames[0];
        for (const fr of nearFrames) {
          if (reach(fr) > reach(best)) best = fr;
        }
        tailSnapPeakMs = best.ms;
      }
    }

    // Trail timing around this attack
    const anchorMs = releaseMarkerMs ?? d.ms;
    const trailsEv = pe.filter((e) => e.kind === "trailStart" && e.ms >= anchorMs - 250 && e.ms <= anchorMs + 80);
    const trailStart = trailsEv.length > 0 ? trailsEv[trailsEv.length - 1] : null;
    const trailStartMs = trailStart ? trailStart.ms : null;
    let trailFirstVisMs: number | null = null;
    let trailLastVisMs: number | null = null;
    if (trailStartMs !== null) {
      const bornSec = trailStart!.bornSec as number;
      const tFrames = pf.filter((fr) => fr.ms >= trailStartMs - 20 && fr.ms <= trailStartMs + 500 && fr.trails.some((tr) => Math.abs(tr.bornSec - bornSec) < 0.12 && tr.drawn));
      if (tFrames.length > 0) {
        trailFirstVisMs = tFrames[0].ms;
        trailLastVisMs = tFrames[tFrames.length - 1].ms;
      }
    }

    // Projectile visibility (predicted OR server)
    let projSource = "none";
    let projSpawnMs: number | null = null;
    let projLastVisMs: number | null = null;
    let projLastEdgeDist: number | null = null;
    let projRemovedMs: number | null = null;

    if (flightUid !== null) {
      const visFrames = pf.filter((fr) => fr.predShots.some((s) => s.uid === flightUid && s.vis));
      if (visFrames.length > 0) {
        projSource = "predicted";
        projSpawnMs = visFrames[0].ms;
        const lastFr = visFrames[visFrames.length - 1];
        projLastVisMs = lastFr.ms;
        projLastEdgeDist = lastFr.predShots.find((s) => s.uid === flightUid)?.edgeDist ?? null;
        projRemovedMs = predRem ? predRem.ms : null;
      } else {
        // Check if it was hidden/melee or awaitingMuzzle
        const anyFrames = pf.filter((fr) => fr.predShots.some((s) => s.uid === flightUid));
        if (anyFrames.length > 0) {
          projSource = "predicted(hidden)";
          projRemovedMs = predRem ? predRem.ms : null;
        }
      }
    }

    // Check server projectile visibility in case predicted didn't cover it
    const srvProjFrames = pf.filter((fr) => fr.ms >= winStart && fr.ms <= winEnd && fr.srvProjs.some((p) => p.vis));
    if (projSource === "none" && srvProjFrames.length > 0) {
      projSource = "server";
      projSpawnMs = srvProjFrames[0].ms;
      const lastFr = srvProjFrames[srvProjFrames.length - 1];
      projLastVisMs = lastFr.ms;
      projLastEdgeDist = lastFr.srvProjs[0]?.edgeDist ?? null;
      const nextFr = pf.find((fr) => fr.ms > lastFr.ms && fr.srvProjs.length === 0);
      projRemovedMs = nextFr ? nextFr.ms : null;
    }

    const hitEv = pe.find((e) => e.kind === "targetHit" && Math.abs(e.ms - d.ms) <= 35) ?? null;
    const numEv = pe.find((e) => e.kind === "damageNumberAdd" && Math.abs(e.ms - d.ms) <= 35) ?? null;
    const flashFrame = pf.find((fr) => fr.ms >= d.ms - 25 && fr.ms <= d.ms + 80 && (fr.foeFlash > 0.01 || fr.foeHitFlash > 0.01)) ?? null;

    const round1 = (v: number | null) => (v === null ? null : Number(v.toFixed(1)));
    rows.push({
      phase,
      index: i + 1,
      clip: (atkStart?.playClip as string | null) ?? null,
      variant: (atkStart?.variant as number | null) ?? null,
      serverAttackTick: srvAtk ? ((srvAtk.evTick ?? srvAtk.tick) as number) : null,
      serverDamageTick: srvDmg ? ((srvDmg.evTick ?? srvDmg.tick) as number) : evTick,
      windupStartMs: round1(windupStartMs),
      releaseMarkerMs: round1(releaseMarkerMs),
      attackStartMs: round1(atkStart ? atkStart.ms : null),
      tailSnapPeakMs: round1(tailSnapPeakMs),
      trailStartMs: round1(trailStartMs),
      trailFirstVisMs: round1(trailFirstVisMs),
      trailLastVisMs: round1(trailLastVisMs),
      projSpawnMs: round1(projSpawnMs),
      projLastVisMs: round1(projLastVisMs),
      projLastEdgeDist: projLastEdgeDist,
      projRemovedMs: round1(projRemovedMs),
      projSource,
      damageMs: round1(d.ms),
      flashMs: round1(flashFrame ? flashFrame.ms : hitEv ? hitEv.ms : null),
      numberMs: round1(numEv ? numEv.ms : null),
      deltaSnapToDamageMs: tailSnapPeakMs !== null ? round1(d.ms - tailSnapPeakMs) : null,
      deltaReleaseToDamageMs: releaseMarkerMs !== null ? round1(d.ms - releaseMarkerMs) : null,
      deltaProjEndToDamageMs: projRemovedMs !== null ? round1(d.ms - projRemovedMs) : null,
      deltaProjLastVisToDamageMs: projLastVisMs !== null ? round1(d.ms - projLastVisMs) : null,
    });
  }
  return rows;
}

function fmt(v: number | null, suffix = ""): string {
  return v === null ? "-" : `${v}${suffix}`;
}

function printTable(title: string, rows: AttackRow[]): void {
  console.log(`\n=== ${title} ===`);
  console.log("| # | clip | srvAtk->Dmg | windup->rel | rel->dmg (ms/f60) | snap->dmg (ms/f60) | projSrc | projSpawn->rem | lastVis->dmg (ms/f60) | rem->dmg (ms) | lastEdgeM | trailStart->rel |");
  console.log("|---|---|---:|---:|---:|---:|---|---:|---:|---:|---:|---:|");
  for (const r of rows) {
    const t0 = r.windupStartMs ?? r.releaseMarkerMs ?? r.damageMs ?? 0;
    const windToRel = r.windupStartMs !== null && r.releaseMarkerMs !== null ? Number((r.releaseMarkerMs - r.windupStartMs).toFixed(1)) : null;
    const relToDmgF = r.deltaReleaseToDamageMs !== null ? (r.deltaReleaseToDamageMs / 16.667).toFixed(1) : "-";
    const snapToDmgF = r.deltaSnapToDamageMs !== null ? (r.deltaSnapToDamageMs / 16.667).toFixed(1) : "-";
    const lastVisF = r.deltaProjLastVisToDamageMs !== null ? (r.deltaProjLastVisToDamageMs / 16.667).toFixed(1) : "-";
    const projDur = r.projSpawnMs !== null && r.projRemovedMs !== null ? Number((r.projRemovedMs - r.projSpawnMs).toFixed(1)) : null;
    const trailToRel = r.trailStartMs !== null && r.releaseMarkerMs !== null ? Number((r.trailStartMs - r.releaseMarkerMs).toFixed(1)) : null;
    void t0;
    console.log(
      `| ${r.index} | ${r.clip ?? "-"} | ${fmt(r.serverAttackTick)}->${fmt(r.serverDamageTick)} | ${fmt(windToRel, "ms")} | ${fmt(r.deltaReleaseToDamageMs)} / ${relToDmgF}f | ${fmt(r.deltaSnapToDamageMs)} / ${snapToDmgF}f | ${r.projSource} | ${fmt(projDur, "ms")} | ${fmt(r.deltaProjLastVisToDamageMs)} / ${lastVisF}f | ${fmt(r.deltaProjEndToDamageMs)} | ${fmt(r.projLastEdgeDist)} | ${fmt(trailToRel, "ms")} |`,
    );
  }
}

async function main(): Promise<number> {
  mkdirSync(OUT, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), `sync-measure-${TAG}-`));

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
    const progOf = (id: string) => catalogue.programs.find((x) => x.id === id)!.def;

    // Stage ranged scene matching recordSudoV3Match.ts Scene 1
    await stage("setup ranged", (m) => {
      const controllers = Reflect.get(m, "bots") as Array<unknown> | undefined;
      if (controllers) controllers[enemySeat] = null;
      grantCredits(m.world, info.seat, 16000, "passive");
      commitBuild(m.ctx, m.world, info.seat, { augments: { compute: 12 }, programs: [progOf("needle")] });
      for (const e of [selfE(m), foeE(m)]) {
        e.hp = e.maxHp = 8000;
      }
      // Keep other bots away
      for (const r of info.roster) {
        if (r.seat === info.seat || r.seat === enemySeat) continue;
        const oe = getEntity(m.world, m.world.players[r.seat].entityId);
        if (oe) {
          oe.atkReadyTick = m.world.tick + 3000;
          put(oe, side(180), 28.7);
        }
      }
      put(selfE(m), spot.x, spot.y);
      put(foeE(m), spot.x + fwd * 5.3, spot.y + 0.2);
      for (let i = 0; i < 5; i++) {
        createDrone(m.ctx, m.world, selfE(m).team === 0 ? 0 : 1, 0, i < 3 ? "melee" : "ranged", spot.x - fwd * (2 + i * 0.85), spot.y - 2.5);
      }
      submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: foeE(m).x, y: spot.y + 1.5 });
    });
    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 2}, ${spot.y}, 24, false)`);
    await tab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      const me = a.figures.find(f => f.seat === ${g}.match.seat);
      return me && me.figure === '${FIGURE}' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
    })()`, "figures ready", 45000);
    await sleep(400);

    // The bone whose furthest reach toward the target is the strike: SYNC_BONE names it for any other figure.
    const boneName = process.env.SYNC_BONE ?? (FIGURE === "sudo" ? "spring_tail_end" : "socket_hand_r");
    await tab.eval(`(${INSTALL_PROBE})(${enemySeat}, ${JSON.stringify(boneName)})`);

    const ground = (x: number, y: number) => tab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${x},${y})`);
    const foe = () => tab.eval<{ x: number; y: number; sx: number; sy: number }>(`${g}.assetDebug().figures.find(f => f.seat === ${enemySeat})`);

    // --- PHASE 1: RANGED 1..6 ---
    await tab.eval(`window.__syncProbe.phase = "ranged"`);
    const walk = await ground(spot.x + fwd * 0.8, spot.y - 0.85);
    await clickAt(tab, walk.x, walk.y, "right");
    await stage("return fire", (m) => submitCommand(m.ctx, m.world, enemySeat, { type: "attack", target: selfE(m).alias[foeE(m).team === 0 ? 0 : 1] }));
    await sleep(500);
    const target = await foe();
    await clickAt(tab, target.sx, target.sy, "right");
    const targetAlias = await stage("target handle", (m) => foeE(m).alias[selfE(m).team === 0 ? 0 : 1]);
    await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
    await sleep(1300);
    await stage("sidestep", (m) => submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: foeE(m).x, y: foeE(m).y + 0.85 }));
    await sleep(650);
    await stage("target returns fire", (m) => submitCommand(m.ctx, m.world, enemySeat, { type: "attack", target: selfE(m).alias[foeE(m).team === 0 ? 0 : 1] }));
    // Wait until at least 6 ranged basic attack damages have landed (up to 7s)
    await tab.waitFor(`window.__syncProbe.events.filter(e => e.phase === "ranged" && e.kind === "combatDamage").length >= 6`, "6 ranged hits", 9000);
    await sleep(350);
    await pressKey(tab, "KeyS", "s", 83);
    await tab.eval(`window.__syncProbe.phase = "pause"`);
    await sleep(600);

    // --- PHASE 2: MELEE 1..3 (via foreignCommand, matching recordSudoV3Match.ts Scene 2) ---
    const meleeAlias = await stage("melee close distance", (m) => {
      const me = selfE(m);
      const fo = foeE(m);
      me.hp = me.maxHp = 8000;
      fo.hp = fo.maxHp = 8000;
      me.targetId = 0;
      fo.targetId = 0;
      put(me, spot.x, spot.y);
      put(fo, me.x + fwd * 1.35, me.y + 0.05);
      fo.atkReadyTick = m.world.tick + 1200;
      return fo.alias[me.team === 0 ? 0 : 1];
    });
    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 0.7}, ${spot.y}, 24, false)`);
    await sleep(300);
    await tab.eval(`window.__syncProbe.phase = "melee"`);
    await tab.eval(`${g}.foreignCommand({type:"attack",target:${meleeAlias}},"script")`);
    await tab.waitFor(`window.__syncProbe.events.filter(e => e.phase === "melee" && e.kind === "combatDamage").length >= 3`, "3 melee hits", 8000);
    await sleep(400);
    await pressKey(tab, "KeyS", "s", 83);
    await tab.eval(`window.__syncProbe.phase = "pause2"`);
    await sleep(600);

    // --- PHASE 3: MELEE 1..3 via direct right-click ---
    await stage("melee click setup", (m) => {
      const me = selfE(m);
      const fo = foeE(m);
      me.hp = me.maxHp = 8000;
      fo.hp = fo.maxHp = 8000;
      fo.atkReadyTick = m.world.tick + 1200;
      put(fo, me.x + fwd * 1.35, me.y + 0.05);
    });
    await sleep(250);
    await tab.eval(`window.__syncProbe.phase = "melee_click"`);
    const mfoe = await foe();
    await clickAt(tab, mfoe.sx, mfoe.sy, "right");
    await tab.waitFor(`window.__syncProbe.events.filter(e => e.phase === "melee_click" && e.kind === "combatDamage").length >= 3`, "3 melee click hits", 8000);
    await sleep(400);
    await tab.eval(`window.__syncProbe.phase = "done"`);

    const probe = await tab.eval<{ events: ProbeEvent[]; frames: ProbeFrame[] }>("({ events: window.__syncProbe.events, frames: window.__syncProbe.frames })");
    const rangedRows = analyzePhase("ranged", probe.events, probe.frames, serverEvents);
    const meleeRows = analyzePhase("melee", probe.events, probe.frames, serverEvents);
    const meleeClickRows = analyzePhase("melee_click", probe.events, probe.frames, serverEvents);

    printTable(`${TAG} (${FIGURE}) RANGED 1..6`, rangedRows);
    printTable(`${TAG} (${FIGURE}) MELEE 1..3 (foreignCommand)`, meleeRows);
    printTable(`${TAG} (${FIGURE}) MELEE 1..3 (right-click)`, meleeClickRows);

    const outPath = join(OUT, `measure-${TAG}-${FIGURE}.json`);
    writeFileSync(outPath, JSON.stringify({ tag: TAG, figure: FIGURE, rangedRows, meleeRows, meleeClickRows, events: probe.events, serverEvents, frames: probe.frames, pageErrors }, null, 2));
    console.log(`\nWrote ${outPath} (pageErrors=${pageErrors.length}, events=${probe.events.length}, frames=${probe.frames.length})`);
    if (pageErrors.length > 0) console.error("PAGE ERRORS:", pageErrors);
    return pageErrors.length > 0 ? 1 : 0;
  } finally {
    if (server) await server.close().catch(() => {});
    if (chrome && chrome.exitCode === null) cleanup();
    else if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
  }
}

main().then((c) => process.exit(c)).catch((e) => { console.error(e); cleanup(); process.exit(1); });
