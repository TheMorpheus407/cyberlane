// Measure exact 60 FPS timing, 3D/2D arm-to-slash alignment, and forward lunge metrics for HUSH
// close-range melee (dash->melee, scripted melee, right-click melee) plus ranged non-regression.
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
const TAG = process.env.SYNC_TAG ?? "hush-r2";
const FIGURE = process.env.SYNC_FIGURE ?? "hush";
const OUT = process.env.SYNC_OUT ? resolve(process.env.SYNC_OUT) : join(repo, "tmp", "remote-out", "hush-melee-measure");
const DIST = process.env.SYNC_DIST ? resolve(process.env.SYNC_DIST) : join(repo, "tmp", "measure-hush-dist");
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
        serverEvents.push({ type: "damage", tick: e.tick, targetId: e.targetId, amount: e.amount });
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

const INSTALL_PROBE = `((foeSeat, boneName, W, H) => {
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

  const tagShots = () => {
    const shots = g.attackPred?.shots ?? [];
    for (const s of shots) {
      if (!s.__uid) s.__uid = state.nextShotUid++;
    }
  };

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

  const origAtkStart = g.units.attackStart.bind(g.units);
  g.units.attackStart = (...args) => {
    const [id, targetId, predicted] = args;
    const fig = g.units.figureOf(id);
    const d = fig?.director;
    const preppedBefore = Boolean(d?.action?.prepped);
    origAtkStart(...args);
    if (id === selfId()) {
      const act = d?.action;
      logEv("attackStart", {
        targetId,
        predicted: Boolean(predicted),
        preppedBefore,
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

  if (g.figureFx?.startAttackTrail) {
    const origTrail = g.figureFx.startAttackTrail.bind(g.figureFx);
    g.figureFx.startAttackTrail = (now, unitId, figId, kind, color, ox, oy, dx, dy, initPos, combo) => {
      const res = origTrail(now, unitId, figId, kind, color, ox, oy, dx, dy, initPos, combo);
      if (unitId === selfId()) {
        logEv("trailStart", {
          trailKind: kind,
          combo,
          bornSec: res?.born ?? now,
          life: res?.life ?? null,
          trackBone: Boolean(res?.trackBone),
        });
      }
      return res;
    };
  }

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

  const origUpdate = g.attackPred.update.bind(g.attackPred);
  g.attackPred.update = (now, est, p, at, alive, render) => {
    const before = new Set(g.attackPred.shots);
    const fired = origUpdate(now, est, p, at, alive, render);
    tagShots();
    const after = new Set(g.attackPred.shots);
    for (const s of after) {
      if (!before.has(s)) {
        const t = at(s.target);
        const dist = t ? Math.hypot(t.x - p.x, t.y - p.y) : null;
        logEv("predFlightNew", { uid: s.__uid, target: s.target, firedTick: s.firedTick, dist });
      }
    }
    for (const s of before) {
      if (!after.has(s)) {
        logEv("predFlightRemoved", { uid: s.__uid, target: s.target, hitTick: s.hitTick, hideBolt: Boolean(s.hideBolt) });
      }
    }
    return fired;
  };

  const origSchedHit = g.attackPred.scheduleHit.bind(g.attackPred);
  g.attackPred.scheduleHit = (target, tick) => {
    origSchedHit(target, tick);
    tagShots();
    const s = g.attackPred.shots.find((x) => x.target === target && x.hitTick === tick);
    logEv("predScheduleHit", { uid: s?.__uid ?? null, target, hitTick: tick, launchTick: s?.launchTick ?? null });
  };

  const origMuzzle = g.attackPred.muzzlePoint.bind(g.attackPred);
  g.attackPred.muzzlePoint = (...args) => {
    const s = origMuzzle(...args);
    tagShots();
    if (s) {
      const tip = args[0];
      const err = tip ? Math.hypot(s.x - tip.x, s.y - tip.z, s.h - tip.y) : 0;
      logEv("predMuzzlePoint", { uid: s.__uid, target: s.target, err: Number(err.toFixed(4)) });
    }
    return s;
  };

  const origDamage = g.combat.damage.bind(g.combat);
  g.combat.damage = (ev, target, source, self, shape, flight, now, rig, displayed) => {
    if (ev.attacker === selfId() && ev.sourceKind === "basicAttack") {
      logEv("combatDamage", {
        evTick: ev.tick,
        target: ev.target,
        amount: ev.amount,
        flightUid: flight?.__uid ?? null,
        flightHitTick: flight?.hitTick ?? null,
      });
    }
    return origDamage(ev, target, source, self, shape, flight, now, rig, displayed);
  };

  const origHit = g.units.hit.bind(g.units);
  g.units.hit = (id, impact, dx, dy, color) => {
    if (id === foeId()) {
      logEv("targetHit", { target: id, heavy: Boolean(impact?.heavy) });
    }
    return origHit(id, impact, dx, dy, color);
  };

  const origNumAdd = g.combat.numbers.model.add.bind(g.combat.numbers.model);
  g.combat.numbers.model.add = (receipt, now) => {
    if (receipt.target === foeId() && receipt.source === selfId()) {
      logEv("damageNumberAdd", { target: receipt.target, amount: receipt.amount });
    }
    return origNumAdd(receipt, now);
  };

  // Helper: nearest point on segment AB to P in 3D
  const nearestOnSeg = (px, py, pz, ax, ay, az, bx, by, bz) => {
    const abx = bx - ax, aby = by - ay, abz = bz - az;
    const len2 = abx * abx + aby * aby + abz * abz;
    const t = len2 < 1e-9 ? 0 : Math.max(0, Math.min(1, ((px - ax) * abx + (py - ay) * aby + (pz - az) * abz) / len2));
    const qx = ax + abx * t, qy = ay + aby * t, qz = az + abz * t;
    const dx = px - qx, dy = py - qy, dz = pz - qz;
    return { dist: Math.hypot(dx, dy, dz), qx, qy, qz };
  };

  const origRender = g.renderer.render.bind(g.renderer);
  const tmpV = g.fxTmp.clone();
  const readBone = (sid, name) => {
    if (!g.units.boneWorld(sid, name, tmpV)) return null;
    return [tmpV.x, tmpV.y, tmpV.z];
  };

  g.renderer.render = (scene, camera) => {
    const res = origRender(scene, camera);
    if (scene !== g.scene) return res;
    if (state.phase === "dash_melee" || state.phase === "melee" || state.phase === "melee_click" || state.phase === "ranged") {
      const sid = selfId();
      const fid = foeId();
      const c = clock();
      const fig = g.units.figureOf(sid);
      const d = fig?.director;
      const act = d?.action;
      const ownPos = g.lastPos.get(sid);
      const foePos = g.lastPos.get(fid);

      let dx = 1, dy = 0;
      if (ownPos && foePos) {
        const vx = foePos.x - ownPos.x, vy = foePos.y - ownPos.y;
        const l = Math.hypot(vx, vy) || 1;
        dx = vx / l;
        dy = vy / l;
      }
      // Left vector perpendicular to facing (dx, dy) in map XZ: (dy, -dx)
      const lx = dy, ly = -dx;
      const projRel = (pt) => {
        if (!pt || !ownPos) return null;
        const rx = pt[0] - ownPos.x, rz = pt[2] - ownPos.y;
        return {
          fwd: Number((rx * dx + rz * dy).toFixed(3)),
          side: Number((rx * lx + rz * ly).toFixed(3)),
          h: Number(pt[1].toFixed(3)),
          world: [Number(pt[0].toFixed(3)), Number(pt[1].toFixed(3)), Number(pt[2].toFixed(3))],
        };
      };

      const hand = projRel(readBone(sid, boneName));
      const hips = projRel(readBone(sid, "hips"));
      const head = projRel(readBone(sid, "head"));
      const footL = projRel(readBone(sid, "leftFoot"));
      const footR = projRel(readBone(sid, "rightFoot"));
      const handL = projRel(readBone(sid, "leftHand"));
      const elbowL = projRel(readBone(sid, "leftLowerArm"));
      const skullTop = projRel(readBone(sid, "socket_head_top"));

      // Exact East-facing 51 deg match-camera screenY check of left arm vs skull
      let leftArmOverSkullM = null;
      if (skullTop && handL && elbowL) {
        const sin51 = 0.77714596, cos51 = 0.62932039;
        const sySkull = cos51 * skullTop.h + sin51 * skullTop.side;
        const syL = Math.max(cos51 * handL.h + sin51 * handL.side, cos51 * elbowL.h + sin51 * elbowL.side);
        leftArmOverSkullM = Number((syL - sySkull).toFixed(3));
      }

      // Extract ACTUAL uploaded WebGL ribbon centerline from FigureFxRenderer!
      const rdr = g.figureFxRenderer;
      const vCount = rdr?.vertCount ?? 0;
      const posArr = rdr?.posArr;
      let ribbon = null;
      if (vCount >= 6 && posArr && hand) {
        const nSegs = Math.floor(vCount / 6);
        let bestDist = Infinity;
        let bestPt = null;
        let minH = Infinity, maxH = -Infinity;
        let leadPt = null;
        for (let k = 0; k < nSegs; k++) {
          const b0 = k * 6 * 3;
          const b1 = (k * 6 + 1) * 3;
          const b2 = (k * 6 + 2) * 3;
          const b5 = (k * 6 + 5) * 3;
          const ax = 0.5 * (posArr[b0] + posArr[b1]);
          const ay = 0.5 * (posArr[b0 + 1] + posArr[b1 + 1]);
          const az = 0.5 * (posArr[b0 + 2] + posArr[b1 + 2]);
          const bx = 0.5 * (posArr[b2] + posArr[b5]);
          const by = 0.5 * (posArr[b2 + 1] + posArr[b5 + 1]);
          const bz = 0.5 * (posArr[b2 + 2] + posArr[b5 + 2]);
          minH = Math.min(minH, ay, by);
          maxH = Math.max(maxH, ay, by);
          const near = nearestOnSeg(hand.world[0], hand.world[1], hand.world[2], ax, ay, az, bx, by, bz);
          if (near.dist < bestDist) {
            bestDist = near.dist;
            bestPt = [near.qx, near.qy, near.qz];
          }
          if (k === nSegs - 1) leadPt = [bx, by, bz];
        }
        let screenPx = null;
        if (bestPt && g.rig?.toScreen) {
          const sHand = g.rig.toScreen(hand.world[0], hand.world[1], hand.world[2], W, H);
          const sNear = g.rig.toScreen(bestPt[0], bestPt[1], bestPt[2], W, H);
          if (sHand.visible && sNear.visible) {
            screenPx = Number(Math.hypot(sHand.x - sNear.x, sHand.y - sNear.y).toFixed(1));
          }
        }
        const leadDist = leadPt ? Math.hypot(hand.world[0] - leadPt[0], hand.world[1] - leadPt[1], hand.world[2] - leadPt[2]) : null;
        ribbon = {
          segs: nSegs,
          minH: Number(minH.toFixed(3)),
          maxH: Number(maxH.toFixed(3)),
          nearDist3D: Number(bestDist.toFixed(3)),
          nearHeightDiff: bestPt ? Number((hand.world[1] - bestPt[1]).toFixed(3)) : null,
          leadDist3D: leadDist !== null ? Number(leadDist.toFixed(3)) : null,
          screenPx,
        };
      }

      const trails = (g.figureFx?.trails ?? [])
        .filter((tr) => tr.active && tr.unitId === sid)
        .map((tr) => ({
          bone: tr.bone,
          bornSec: Number(tr.born.toFixed(4)),
          age: Number(((c.ms / 1000 - tr.born) / Math.max(0.01, tr.life)).toFixed(3)),
          samples: tr.sampleCount,
          trackBone: Boolean(tr.trackBone),
          drawn: tr.figureId === "sudo" ? tr.sampleCount >= 3 : tr.trackBone ? tr.sampleCount >= 2 : true,
        }));

      tagShots();
      const predShots = (g.attackPred?.shots ?? []).map((s) => ({
        uid: s.__uid,
        vis: !s.awaitingMuzzle && !s.hideBolt && s.withdrawn === null,
        hideBolt: Boolean(s.hideBolt),
        hitTick: s.hitTick,
      }));
      const foeVis = g.units.visuals.get(fid);
      const foeFlash = foeVis ? Number((foeVis.contact?.light?.value ?? 0).toFixed(3)) : 0;
      const foeHitFlash = foeVis?.figure ? Number((foeVis.figure.director.hitFlash(c.ms / 1000) ?? 0).toFixed(3)) : 0;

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
        chosen: d?.chosen ?? null,
        clip: act?.playClip ?? null,
        clipTime: clipTime !== null ? Number(clipTime.toFixed(4)) : null,
        mark: act?.mark ?? null,
        markAtMs: act ? Number((act.markAt * 1000).toFixed(2)) : null,
        prepped: Boolean(act?.prepped),
        variant: d?.lastAttackVariant ?? null,
        handFwd: hand?.fwd ?? null,
        handH: hand?.h ?? null,
        handSide: hand?.side ?? null,
        hipsFwd: hips?.fwd ?? null,
        hipsH: hips?.h ?? null,
        headFwd: head?.fwd ?? null,
        footLFwd: footL?.fwd ?? null,
        footRFwd: footR?.fwd ?? null,
        leftArmOverSkullM,
        ribbon,
        trails,
        predShots,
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
  chosen: string | null;
  clip: string | null;
  clipTime: number | null;
  mark: number | null;
  markAtMs: number | null;
  prepped: boolean;
  variant: number | null;
  handFwd: number | null;
  handH: number | null;
  handSide: number | null;
  hipsFwd: number | null;
  hipsH: number | null;
  headFwd: number | null;
  footLFwd: number | null;
  footRFwd: number | null;
  leftArmOverSkullM: number | null;
  ribbon: {
    segs: number;
    minH: number;
    maxH: number;
    nearDist3D: number;
    nearHeightDiff: number | null;
    leadDist3D: number | null;
    screenPx: number | null;
  } | null;
  trails: Array<{ bone: string; bornSec: number; age: number; samples: number; trackBone: boolean; drawn: boolean }>;
  predShots: Array<{ uid: number; vis: boolean; hideBolt: boolean; hitTick: number | null }>;
  foeFlash: number;
  foeHitFlash: number;
  distToFoe: number | null;
}

interface MeleeRow {
  phase: string;
  index: number;
  clip: string | null;
  srvAtkTick: number | null;
  srvDmgTick: number | null;
  wuToRelMs: number | null;
  relToDmgMs: number | null;
  peakToDmgMs: number | null;
  trailStartToDmgMs: number | null;
  trailAgeAtDmg: number | null;
  trailVisAtDmg: boolean;
  dmgCt: number | null;
  handFwdAtDmg: number | null;
  handHAtDmg: number | null;
  nearDist3DAtDmg: number | null;
  heightDiffAtDmg: number | null;
  screenPxAtDmg: number | null;
  hipsLungeM: number | null;
  headLungeM: number | null;
  maxHandFwdM: number | null;
  strideM: number | null;
  maxLeftOverSkullM: number | null;
  boltVis: boolean;
  muzzleErrM: number | null;
}

function analyzePhase(phase: string, events: ProbeEvent[], frames: ProbeFrame[]): MeleeRow[] {
  const pe = events.filter((e) => e.phase === phase);
  const pf = frames.filter((f) => f.phase === phase);
  const dmgs = pe.filter((e) => e.kind === "combatDamage");
  const rows: MeleeRow[] = [];

  for (let i = 0; i < dmgs.length; i++) {
    const d = dmgs[i];
    const prevDmgMs = i > 0 ? dmgs[i - 1].ms : -Infinity;
    const evTick = d.evTick as number;

    const viewAtks = pe.filter((e) => e.kind === "viewAttackEv" && (e.evTick as number) <= evTick && (e.evTick as number) >= evTick - 18);
    const srvAtk = viewAtks.length > 0 ? viewAtks[viewAtks.length - 1] : null;
    const flightUid = (d.flightUid as number | null) ?? (pe.find((e) => e.kind === "predScheduleHit" && e.hitTick === evTick)?.uid as number | null) ?? null;
    const predMuzzle = flightUid !== null ? pe.find((e) => e.kind === "predMuzzlePoint" && e.uid === flightUid) : null;

    const atkStarts = pe.filter((e) => e.kind === "attackStart" && e.ms >= Math.max(prevDmgMs - 100, d.ms - 700) && e.ms <= d.ms + 40);
    const atkStart = atkStarts.length > 0 ? atkStarts[atkStarts.length - 1] : null;
    const preps = atkStart ? pe.filter((e) => e.kind === "prepAttack" && e.ms <= atkStart.ms + 5 && e.ms >= atkStart.ms - 350) : [];
    const prep = preps.length > 0 ? preps[preps.length - 1] : null;

    const windupMs = prep ? prep.ms : atkStart ? atkStart.ms : null;
    const relMs = atkStart && typeof atkStart.markAtSec === "number" ? (atkStart.markAtSec as number) * 1000 : atkStart ? atkStart.ms : null;

    // Frame closest to damage event
    const dmgFrame = pf.reduce<ProbeFrame | null>((best, fr) => (!best || Math.abs(fr.ms - d.ms) < Math.abs(best.ms - d.ms) ? fr : best), null);

    // Strike window for kinematic measurements: [d.ms - 260, d.ms + 120] (or around relMs if desynced!)
    const winLo = Math.min(d.ms - 260, (relMs ?? d.ms) - 180);
    const winHi = Math.max(d.ms + 120, (relMs ?? d.ms) + 160);
    const winFrames = pf.filter((fr) => fr.ms >= winLo && fr.ms <= winHi && fr.handFwd !== null);

    // Physical forward strike peak frame inside strike window
    let peakMs: number | null = null;
    let maxHandFwd: number | null = null;
    let hipsLunge: number | null = null;
    let headLunge: number | null = null;
    let strideM: number | null = null;
    let maxLeftOver: number | null = null;

    if (winFrames.length > 0) {
      let bestHand = winFrames[0];
      let minHips = Infinity, maxHips = -Infinity;
      let minHead = Infinity, maxHead = -Infinity;
      let maxStride = 0;
      let worstLeft = -9;
      for (const fr of winFrames) {
        if ((fr.handFwd as number) > (bestHand.handFwd as number)) bestHand = fr;
        if (fr.hipsFwd !== null) {
          minHips = Math.min(minHips, fr.hipsFwd);
          maxHips = Math.max(maxHips, fr.hipsFwd);
        }
        if (fr.headFwd !== null) {
          minHead = Math.min(minHead, fr.headFwd);
          maxHead = Math.max(maxHead, fr.headFwd);
        }
        if (fr.footLFwd !== null && fr.footRFwd !== null) {
          maxStride = Math.max(maxStride, Math.abs(fr.footLFwd - fr.footRFwd));
        }
        if (fr.leftArmOverSkullM !== null) worstLeft = Math.max(worstLeft, fr.leftArmOverSkullM);
      }
      peakMs = bestHand.ms;
      maxHandFwd = bestHand.handFwd;
      if (isFinite(minHips) && isFinite(maxHips)) hipsLunge = Number((maxHips - minHips).toFixed(3));
      if (isFinite(minHead) && isFinite(maxHead)) headLunge = Number((maxHead - minHead).toFixed(3));
      strideM = Number(maxStride.toFixed(3));
      if (worstLeft > -8) maxLeftOver = Number(worstLeft.toFixed(3));
    }

    const trailsEv = pe.filter((e) => e.kind === "trailStart" && e.ms >= Math.max(prevDmgMs, d.ms - 450) && e.ms <= d.ms + 40);
    const trailEv = trailsEv.length > 0 ? trailsEv[trailsEv.length - 1] : null;
    const activeTrailAtDmg = dmgFrame?.trails.find((tr) => tr.drawn) ?? null;

    const boltVis = flightUid !== null && pf.some((fr) => fr.predShots.some((s) => s.uid === flightUid && s.vis));
    const r1 = (v: number | null) => (v === null ? null : Number(v.toFixed(1)));

    rows.push({
      phase,
      index: i + 1,
      clip: (atkStart?.playClip as string | null) ?? dmgFrame?.clip ?? null,
      srvAtkTick: srvAtk ? ((srvAtk.evTick ?? srvAtk.tick) as number) : null,
      srvDmgTick: evTick,
      wuToRelMs: windupMs !== null && relMs !== null ? r1(relMs - windupMs) : null,
      relToDmgMs: relMs !== null ? r1(d.ms - relMs) : null,
      peakToDmgMs: peakMs !== null ? r1(d.ms - peakMs) : null,
      trailStartToDmgMs: trailEv ? r1(d.ms - trailEv.ms) : null,
      trailAgeAtDmg: activeTrailAtDmg ? activeTrailAtDmg.age : null,
      trailVisAtDmg: Boolean(activeTrailAtDmg && dmgFrame?.ribbon),
      dmgCt: dmgFrame?.clipTime ?? null,
      handFwdAtDmg: dmgFrame?.handFwd ?? null,
      handHAtDmg: dmgFrame?.handH ?? null,
      nearDist3DAtDmg: dmgFrame?.ribbon?.nearDist3D ?? null,
      heightDiffAtDmg: dmgFrame?.ribbon?.nearHeightDiff ?? null,
      screenPxAtDmg: dmgFrame?.ribbon?.screenPx ?? null,
      hipsLungeM: hipsLunge,
      headLungeM: headLunge,
      maxHandFwdM: maxHandFwd,
      strideM,
      maxLeftOverSkullM: maxLeftOver,
      boltVis,
      muzzleErrM: predMuzzle ? (predMuzzle.err as number) : null,
    });
  }
  return rows;
}

function f60(ms: number | null): string {
  return ms === null ? "-" : `${ms.toFixed(1)}ms/${(ms / 16.667).toFixed(1)}f`;
}

function printTable(title: string, rows: MeleeRow[]): void {
  console.log(`\n=== ${title} ===`);
  console.log("| # | clip | srv | wu->rel | rel->dmg | peak->dmg | trStart->dmg | trVis@dmg (age) | dmgCt | hand->tr 3D / ΔH / px | lunge hip/head/reach/stride | L_over | bolt |");
  console.log("|---|---|---:|---:|---:|---:|---:|---|---:|---|---|---:|---|");
  for (const r of rows) {
    const tr = r.trailVisAtDmg ? `YES (${r.trailAgeAtDmg ?? "-"})` : "NO";
    const sp = r.nearDist3DAtDmg !== null ? `${r.nearDist3DAtDmg}m / ${r.heightDiffAtDmg}m / ${r.screenPxAtDmg}px` : "NONE";
    const ln = `${r.hipsLungeM ?? "-"} / ${r.headLungeM ?? "-"} / ${r.maxHandFwdM ?? "-"} / ${r.strideM ?? "-"}`;
    console.log(
      `| ${r.index} | ${r.clip ?? "-"} | ${r.srvAtkTick ?? "-"}->${r.srvDmgTick ?? "-"} | ${r.wuToRelMs ?? "-"}ms | ${f60(r.relToDmgMs)} | ${f60(r.peakToDmgMs)} | ${f60(r.trailStartToDmgMs)} | ${tr} | ${r.dmgCt ?? "-"} | ${sp} | ${ln} | ${r.maxLeftOverSkullM ?? "-"} | ${r.boltVis ? "VIS" : "hid"} |`,
    );
  }
}

async function main(): Promise<number> {
  mkdirSync(OUT, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), `hush-melee-measure-${TAG}-`));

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

    await stage("setup arena", (m) => {
      const controllers = Reflect.get(m, "bots") as Array<unknown> | undefined;
      if (controllers) controllers[enemySeat] = null;
      grantCredits(m.world, info.seat, 50000, "passive");
      commitBuild(m.ctx, m.world, info.seat, { augments: { compute: 12 }, programs: [progOf("needle"), progOf("stride")] });
      for (const ps of m.world.players[info.seat].programs) {
        ps.charges = ps.prog.maxCharges;
        ps.fill = 0;
      }
      for (const e of [selfE(m), foeE(m)]) e.hp = e.maxHp = 9000;
      for (const r of info.roster) {
        if (r.seat === info.seat || r.seat === enemySeat) continue;
        const oe = getEntity(m.world, m.world.players[r.seat].entityId);
        if (oe) {
          oe.atkReadyTick = m.world.tick + 3000;
          put(oe, side(180), 28.7);
        }
      }
      put(selfE(m), spot.x, spot.y);
      put(foeE(m), spot.x + fwd * 4.5, spot.y + 0.15);
      foeE(m).atkReadyTick = m.world.tick + 3000;
      for (let i = 0; i < 4; i++) {
        createDrone(m.ctx, m.world, selfE(m).team === 0 ? 0 : 1, 0, i < 2 ? "melee" : "ranged", spot.x - fwd * (2.6 + i * 0.9), spot.y - 3.0);
      }
    });
    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 2.0}, ${spot.y}, 24, true)`);
    await tab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      const me = a.figures.find(f => f.seat === ${g}.match.seat);
      return me && me.figure === '${FIGURE}' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
    })()`, "figures ready", 45000);
    await sleep(400);

    await tab.eval(`(${INSTALL_PROBE})(${enemySeat}, "socket_hand_r", ${W}, ${H})`);
    const foe = () => tab.eval<{ x: number; y: number; sx: number; sy: number }>(`${g}.assetDebug().figures.find(f => f.seat === ${enemySeat})`);
    const targetAlias = await stage("target handle", (m) => foeE(m).alias[selfE(m).team === 0 ? 0 : 1]);

    // --- PHASE 1: D DASH INTO 3 MELEE STRIKES (exact match_combat.mp4 beat!) ---
    await tab.eval(`window.__syncProbe.phase = "dash_melee"`);
    const f1 = await foe();
    await tab.eval(`${g}.foreignCommand({type:"cast",program:"stride",x:${f1.x - fwd * 1.45},y:${f1.y}},"script")`);
    await sleep(780);
    await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
    await tab.waitFor(`window.__syncProbe.events.filter(e => e.phase === "dash_melee" && e.kind === "combatDamage").length >= 3`, "3 dash melee hits", 9000);
    await sleep(350);
    await pressKey(tab, "KeyS", "s", 83);
    await tab.eval(`window.__syncProbe.phase = "pause1"`);
    await sleep(600);

    // --- PHASE 2: STANDING SCRIPTED MELEE 1..3 ---
    await stage("standing melee setup", (m) => {
      const me = selfE(m), fo = foeE(m);
      me.hp = me.maxHp = 9000;
      fo.hp = fo.maxHp = 9000;
      me.targetId = 0;
      fo.targetId = 0;
      fo.atkReadyTick = m.world.tick + 3000;
      put(me, spot.x, spot.y);
      put(fo, me.x + fwd * 1.45, me.y + 0.05);
    });
    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 0.7}, ${spot.y}, 24, true)`);
    await sleep(300);
    await tab.eval(`window.__syncProbe.phase = "melee"`);
    await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
    await tab.waitFor(`window.__syncProbe.events.filter(e => e.phase === "melee" && e.kind === "combatDamage").length >= 3`, "3 melee hits", 9000);
    await sleep(350);
    await pressKey(tab, "KeyS", "s", 83);
    await tab.eval(`window.__syncProbe.phase = "pause2"`);
    await sleep(600);

    // --- PHASE 3: RIGHT-CLICK MELEE 1..3 ---
    await stage("click melee setup", (m) => {
      const me = selfE(m), fo = foeE(m);
      me.hp = me.maxHp = 9000;
      fo.hp = fo.maxHp = 9000;
      fo.atkReadyTick = m.world.tick + 3000;
      put(fo, me.x + fwd * 1.45, me.y + 0.05);
    });
    await sleep(250);
    await tab.eval(`window.__syncProbe.phase = "melee_click"`);
    const mfoe = await foe();
    await clickAt(tab, mfoe.sx, mfoe.sy, "right");
    await tab.waitFor(`window.__syncProbe.events.filter(e => e.phase === "melee_click" && e.kind === "combatDamage").length >= 3`, "3 click melee hits", 9000);
    await sleep(350);
    await pressKey(tab, "KeyS", "s", 83);
    await tab.eval(`window.__syncProbe.phase = "pause3"`);
    await sleep(500);

    // --- PHASE 4: RANGED NON-REGRESSION CHECK (1..3) ---
    await stage("ranged setup", (m) => {
      const me = selfE(m), fo = foeE(m);
      me.hp = me.maxHp = 9000;
      fo.hp = fo.maxHp = 9000;
      fo.atkReadyTick = m.world.tick + 3000;
      put(me, spot.x, spot.y);
      put(fo, me.x + fwd * 5.0, me.y + 0.15);
    });
    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 2.0}, ${spot.y}, 24, true)`);
    await sleep(300);
    await tab.eval(`window.__syncProbe.phase = "ranged"`);
    await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
    await tab.waitFor(`window.__syncProbe.events.filter(e => e.phase === "ranged" && e.kind === "combatDamage").length >= 3`, "3 ranged hits", 9000);
    await sleep(300);
    await tab.eval(`window.__syncProbe.phase = "done"`);

    const probe = await tab.eval<{ events: ProbeEvent[]; frames: ProbeFrame[] }>("({ events: window.__syncProbe.events, frames: window.__syncProbe.frames })");
    const dashRows = analyzePhase("dash_melee", probe.events, probe.frames);
    const meleeRows = analyzePhase("melee", probe.events, probe.frames);
    const clickRows = analyzePhase("melee_click", probe.events, probe.frames);
    const rangedRows = analyzePhase("ranged", probe.events, probe.frames);

    printTable(`${TAG} (${FIGURE}) DASH -> MELEE 1..3`, dashRows);
    printTable(`${TAG} (${FIGURE}) STANDING MELEE 1..3`, meleeRows);
    printTable(`${TAG} (${FIGURE}) RIGHT-CLICK MELEE 1..3`, clickRows);
    printTable(`${TAG} (${FIGURE}) RANGED 1..3 (NON-REGRESSION)`, rangedRows);

    const outPath = join(OUT, `measure-${TAG}-${FIGURE}.json`);
    writeFileSync(outPath, JSON.stringify({
      tag: TAG,
      figure: FIGURE,
      dashRows,
      meleeRows,
      clickRows,
      rangedRows,
      events: probe.events,
      serverEvents,
      pageErrors,
    }, null, 2));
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
