// LUX's effects in one match: her pooled shapes, the ribbons on her sockets, her afterimage, and what she
// remembers per unit between two beats. Her kit (`luxKit.ts`) hands every beat here. Every effect starts at a
// socket of her skeleton, read through `sockets.ts`. Sparks, lights, body motion, hit-stop, the clock and the
// density budget are the effect manager's (`KitStageHost` in `heroFx/heroKit.ts`).
import * as THREE from "three";
import type { BoneWorld, HeroCast, HeroKitStage, KitStageHost } from "../heroFx/heroKit.ts";
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxMeshConfig } from "../sudoFx/fxKit.ts";
import { HologramGhostPool } from "../sudoFx/ghostSnapshot.ts";
import { FxMeshEngine } from "../sudoFx/meshEngine.ts";
import { ShaderWarmup } from "../sudoFx/shaderWarmup.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import { sudoFlowNoiseTexture } from "../sudoFx/textures.ts";
import type { ActiveUplinkChannel, UplinkTransition } from "../uplinkState.ts";

import { basicHit, basicMeleeRelease, basicMeleeWindup, basicRangedRelease, basicRangedWindup, meleeStroke, SWING_BEFORE_HIT, tipRecordTag } from "./basicAttackFx.ts";
import { coneAnticipation, coneRelease } from "./coneKeyLightFx.ts";
import { crownAnticipation, crownPeak } from "./crownFx.ts";
import type { LuxCast, LuxKit, LuxPool } from "./draw.ts";
import { onSocket } from "./draw.ts";
import { makeBeamGeo, makeGroundQuadGeo, makeLightBladeGeo, makeLightConeGeo, makeSCurveGeo, makeUprightQuadGeo } from "./geometries.ts";
import { GLYPH, LUX_GLYPH_FRAG } from "./glyphShader.ts";
import { LUX_GROUND_FRAG } from "./groundShader.ts";
import { LUX_BEAM_FRAG, LUX_GHOST_FRAG, LUX_LIGHT_FRAG } from "./lightShader.ts";
import { lineAnticipation, lineEnd, lineFlight, lineRelease } from "./lineBeamFx.ts";
import { pipShutter, SHUTTER_LEAD } from "./marks.ts";
import { LUX_CHAMPAGNE, LUX_PEARL } from "./palette.ts";
import { programHit } from "./programHitFx.ts";
import { death, kill, reentry, takeHit } from "./reactionFx.ts";
import { LUX_RIBBON_FRAG, RIBBON } from "./ribbonShader.ts";
import { dashFrame, dashLaunch, dashPeak } from "./runwayDashFx.ts";
import { SocketTrailPool } from "./socketTrail.ts";
import type { SocketTrailSpec } from "./socketTrail.ts";
import { isLuxSocket, LUX_SOCKET_HEIGHT, resolveLuxSocket } from "./sockets.ts";
import type { LuxSocket } from "./sockets.ts";
import { spotAnticipation, spotRelease } from "./spotlightFx.ts";
import { targetAnticipation, targetRelease } from "./targetLockFx.ts";
import { uplinkArrive, uplinkBreak, uplinkChannel, uplinkDepart } from "./uplinkFx.ts";

/** A wind-up seen again within this time is the same attack (the game reports a wind-up every frame). */
const WINDUP_WINDOW = 0.3;
/** A shot not seen for this long is gone. */
const SHOT_GONE = 0.06;
/** Seconds after the last frame at dash speed during which her ponytail still draws its long line. */
const DASH_AFTERGLOW = 0.25;

interface Shot {
  sx: number;
  sh: number;
  sy: number;
  x: number;
  h: number;
  y: number;
  seen: number;
  shed: number;
  teamHex: number;
}

export class LuxFxManager implements LuxKit, HeroKitStage {
  private readonly meshes: FxMeshEngine<LuxPool>;
  private readonly trails: SocketTrailPool;
  private readonly ghosts: HologramGhostPool;
  private readonly warmup: ShaderWarmup;

  private readonly meleeWindupAt = new Map<number, number>();
  /** Unit -> time the stroke of its sweep was started, so neither a later frame nor the release starts a second. */
  private readonly meleeStrokeAt = new Map<number, number>();
  /** Unit -> its ranged wind-up: when it was last reported, how long it was when first reported, whether PIP's iris was asked to close. */
  private readonly rangedWindups = new Map<number, { seen: number; length: number; shutter: boolean }>();
  /** Unit -> where it stands and its team colour, from the last frame it was drawn. */
  private readonly drawn = new Map<number, { x: number; y: number; teamHex: number }>();
  private readonly dashShedAt = new Map<number, number>();
  private readonly dashSeenAt = new Map<number, number>();
  private readonly shots = new Map<number, Shot>();
  private readonly tip = new THREE.Vector3();
  private readonly pip = new THREE.Vector3();
  private readonly point = new THREE.Vector3();

  private readonly host: KitStageHost;
  private readonly boneWorld: BoneWorld;

  constructor(scene: THREE.Scene, host: KitStageHost, boneWorld: BoneWorld) {
    this.host = host;
    this.boneWorld = boneWorld;
    const socketWorld = (unitId: number, socket: LuxSocket, out: THREE.Vector3): boolean => resolveLuxSocket(this.boneWorld, unitId, socket, out);
    const upright = makeUprightQuadGeo();
    const flat = makeGroundQuadGeo();
    this.meshes = new FxMeshEngine<LuxPool>(
      scene,
      {
        glyphs: { geometry: upright, fragmentShader: LUX_GLYPH_FRAG, count: 30, renderOrder: 9.0 },
        flatGlyphs: { geometry: flat, fragmentShader: LUX_GLYPH_FRAG, count: 18, renderOrder: 6.5 },
        ribbons: { geometry: makeSCurveGeo(), fragmentShader: LUX_RIBBON_FRAG, count: 10, renderOrder: 8.75 },
        ground: { geometry: flat, fragmentShader: LUX_GROUND_FRAG, count: 10, renderOrder: 6.45, groundFade: true },
        cones: { geometry: makeLightConeGeo(), fragmentShader: LUX_LIGHT_FRAG, count: 10, renderOrder: 8.4, noise: true },
        blades: { geometry: makeLightBladeGeo(), fragmentShader: LUX_LIGHT_FRAG, count: 10, renderOrder: 8.45, noise: true },
        beams: { geometry: makeBeamGeo(), fragmentShader: LUX_BEAM_FRAG, count: 8, renderOrder: 8.95 },
      },
      sudoFlowNoiseTexture(),
      (unitId, key, out) => isLuxSocket(key) && socketWorld(unitId, key, out),
    );
    this.trails = new SocketTrailPool(scene, socketWorld);
    this.ghosts = new HologramGhostPool(scene, LUX_GHOST_FRAG, 2);
    this.warmup = new ShaderWarmup(scene, [
      this.meshes.material("glyphs"),
      this.meshes.material("ribbons"),
      this.meshes.material("ground"),
      this.meshes.material("cones"),
      this.meshes.material("beams"),
      this.ghosts.material,
    ]);
  }

  get lights(): KitStageHost["lights"] {
    return this.host.lights;
  }

  get sparks(): KitStageHost["sparks"] {
    return this.host.sparks;
  }

  get motion(): KitStageHost["motion"] {
    return this.host.motion;
  }

  emit(pool: LuxPool, now: number, life: number, x: number, y: number, z: number, teamHex: number, accentHex: number, cfg: FxMeshConfig): void {
    // A sign that grows must grow in both directions (the engine scales each axis on its own): a ring stays a circle.
    const even = pool === "glyphs" && cfg.sx1 !== undefined && cfg.sy0 === undefined && cfg.sy1 === undefined;
    this.meshes.emit(pool, now, life, x, y, z, teamHex, accentHex, even ? { ...cfg, sy1: cfg.sx1 } : cfg);
  }

  scaledCount(n: number): number {
    return this.host.scaledCount(n);
  }

  triggerHitStop(unitId: number, now: number, durationSec: number): void {
    this.host.triggerHitStop(unitId, now, durationSec);
  }

  kick(unitId: number, dirX: number, dirZ: number, strengthPx: number, durationMs: number): void {
    this.host.kick(unitId, dirX, dirZ, strengthPx, durationMs);
  }

  trail(now: number, spec: SocketTrailSpec): void {
    this.trails.start(now, spec);
  }

  schedule(dueAt: number, fn: (now: number) => void): void {
    this.host.schedule(dueAt, fn);
  }

  ghost(now: number, sourceRoot: THREE.Object3D | null | undefined, teamHex: number, life: number): void {
    this.ghosts.capture(now, sourceRoot, teamHex, LUX_CHAMPAGNE, life, 1.5);
  }

  socketPoint(unitId: number, socket: LuxSocket, x: number, y: number): Readonly<{ x: number; y: number; z: number }> {
    return this.socketAt(unitId, socket, x, y, this.point);
  }

  /** Where a socket is now; a figure that is not drawn is taken to stand upright at (`x`, `y`) on the ground. */
  private socketAt(unitId: number, socket: LuxSocket, x: number, y: number, out: THREE.Vector3): THREE.Vector3 {
    if (!resolveLuxSocket(this.boneWorld, unitId, socket, out)) out.set(x, LUX_SOCKET_HEIGHT[socket], y);
    return out;
  }

  // Basic attack: three ranged steps, two melee steps.

  /** While a shot winds up, light gathers at the Applicator's tip. */
  onBasicPrep(now: number, unitId: number, mx: number, mh: number, my: number, progress: number): void {
    this.lights.hold(now, 1000 + unitId, mx, mh, my, LUX_CHAMPAGNE, 1.8, 0.6 * Math.max(0, Math.min(1, progress)), 0.08, 1);
  }

  onBasicRangedRelease(now: number, unitId: number, ox: number, oy: number, mx: number, mh: number, my: number, dx: number, dy: number, teamHex: number, comboStep: number): void {
    const pip = this.socketAt(unitId, "pip", ox, oy, this.pip);
    basicRangedRelease(this, now, unitId, mx, mh, my, pip.x, pip.y, pip.z, dx, dy, teamHex, comboStep);
  }

  onBasicMeleeWindup(now: number, unitId: number, dx: number, dy: number, releaseIn: number): void {
    if (now - (this.meleeWindupAt.get(unitId) ?? -Infinity) < WINDUP_WINDOW) return;
    this.meleeWindupAt.set(unitId, now);
    basicMeleeWindup(this, now, unitId, dx, dy, releaseIn);
  }

  /** Melee: the stroke starts when her hand leaves for the sweep. Ranged: light gathers on the tip, PIP's ring comes up, its iris closes for the flash. */
  onBasicWindupFrame(now: number, unitId: number, melee: boolean, releaseIn: number): void {
    if (melee) {
      if (releaseIn > SWING_BEFORE_HIT || now - (this.meleeStrokeAt.get(unitId) ?? -Infinity) < WINDUP_WINDOW) return;
      this.meleeStrokeAt.set(unitId, now);
      meleeStroke(this, now, unitId, releaseIn);
      return;
    }
    let windup = this.rangedWindups.get(unitId);
    if (!windup) {
      windup = { seen: -Infinity, length: releaseIn, shutter: false };
      this.rangedWindups.set(unitId, windup);
    }
    if (now - windup.seen > WINDUP_WINDOW) {
      windup.length = releaseIn;
      windup.shutter = false;
    }
    windup.seen = now;
    const at = this.drawn.get(unitId);
    const teamHex = at?.teamHex ?? LUX_PEARL;
    const tip = this.socketAt(unitId, "applicator", at?.x ?? 0, at?.y ?? 0, this.tip);
    basicRangedWindup(this, now, unitId, tip.x, tip.y, tip.z, teamHex, this.rangedProgress(windup, releaseIn));
    if (!windup.shutter && releaseIn <= SHUTTER_LEAD) {
      windup.shutter = true;
      const pip = this.socketAt(unitId, "pip", at?.x ?? 0, at?.y ?? 0, this.pip);
      pipShutter(this, now, unitId, pip.x, pip.y, pip.z, teamHex, releaseIn);
    }
  }

  private rangedProgress(windup: { length: number }, releaseIn: number): number {
    return Math.max(0, Math.min(1, 1 - releaseIn / Math.max(0.02, windup.length)));
  }

  /** Whether the sweep had its wind-up is her own reckoning (`meleeWindupAt`), not the manager's. */
  onBasicMeleeRelease(now: number, unitId: number, ox: number, oy: number, dx: number, dy: number, comboStep: number): void {
    const stepped = now - (this.meleeWindupAt.get(unitId) ?? -Infinity) < WINDUP_WINDOW;
    if (now - (this.meleeStrokeAt.get(unitId) ?? -Infinity) >= WINDUP_WINDOW) meleeStroke(this, now, unitId, 0);
    basicMeleeRelease(this, now, unitId, ox, oy, dx, dy, comboStep, stepped);
  }

  onBasicHit(now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, comboStep: number, isMelee: boolean): void {
    basicHit(this, now, targetId, tx, th, ty, dx, dy, teamHex, comboStep, isMelee);
  }

  // Program casts by shape: line, cone, ground area, target, dash, self (and the ultimate).

  /** The anticipation, at the key press; the manager calls `castRelease` at the end of the wind-up. */
  castAnticipation(now: number, cast: HeroCast): void {
    const c = this.luxCast(cast.shape);
    if (cast.kind === "self" || cast.ultimate) crownAnticipation(this, now, c.unitId, c.ox, c.oy, c.teamHex, c.windup, cast.ultimate);
    else if (cast.kind === "move") dashLaunch(this, now, c.unitId, c.ox, c.oy, c.ux, c.uy, c.yaw, cast.dashLength, c.windup, c.teamHex, cast.sourceRoot);
    else if (cast.kind === "line") lineAnticipation(this, now, c);
    else if (cast.kind === "cone") coneAnticipation(this, now, c);
    else if (cast.kind === "circle") spotAnticipation(this, now, c);
    else if (cast.kind === "target") targetAnticipation(this, now, c);
  }

  /** The release leaves from where her hand and PIP are then, not where they were at the key press. */
  castRelease(at: number, cast: HeroCast): void {
    const c = this.luxCast(cast.shape);
    if (cast.kind === "self" || cast.ultimate) crownPeak(this, at, c.unitId, c.ox, c.oy, c.radius, c.teamHex, cast.ultimate);
    else if (cast.kind === "move") dashPeak(this, at, c.ox, c.oy, c.ux, c.uy);
    else if (cast.kind === "line") lineRelease(this, at, c);
    else if (cast.kind === "cone") coneRelease(this, at, c);
    else if (cast.kind === "circle") spotRelease(this, at, c);
    else if (cast.kind === "target") targetRelease(this, at, c);
  }

  /** A cast as her effects see it: its muzzle is the Applicator's tip, and PIP's lens, both where they are now. */
  private luxCast(shape: CastShape): LuxCast {
    const tip = this.socketAt(shape.unitId, "applicator", shape.ox, shape.oy, this.tip);
    const pip = this.socketAt(shape.unitId, "pip", shape.ox, shape.oy, this.pip);
    return { ...shape, mx: tip.x, mh: tip.y, my: tip.z, px: pip.x, ph: pip.y, pz: pip.z };
  }

  /** The beam is drawn from where the shot was first seen. */
  onProgramProjectileFrame(now: number, projId: number, x: number, h: number, y: number, dx: number, dy: number, teamHex: number): void {
    const l = Math.hypot(dx, dy) || 1;
    let shot = this.shots.get(projId);
    if (!shot) {
      shot = { sx: x, sh: h, sy: y, x, h, y, seen: now, shed: 0, teamHex };
      this.shots.set(projId, shot);
    }
    shot.x = x;
    shot.h = h;
    shot.y = y;
    shot.seen = now;
    const shed = now - shot.shed >= 0.035;
    if (shed) shot.shed = now;
    lineFlight(this, now, projId, shot.sx, shot.sh, shot.sy, x, h, y, dx / l, dy / l, teamHex, shed);
  }

  onDashFrame(now: number, unitId: number, x: number, y: number, dx: number, dy: number): void {
    const l = Math.hypot(dx, dy) || 1;
    this.dashSeenAt.set(unitId, now);
    const shed = now - (this.dashShedAt.get(unitId) ?? 0) >= 0.03;
    if (shed) this.dashShedAt.set(unitId, now);
    dashFrame(this, now, unitId, x, y, dx / l, dy / l, shed);
  }

  /**
   * Every frame she is drawn: her two team LEDs (PIP's ring light, the fibre of her ponytail as a light trail),
   * and the undrawn record of the Applicator tip's path that the stroke of a sweep takes up.
   */
  onFigureFrame(now: number, unitId: number, x: number, y: number, teamHex: number): void {
    const at = this.drawn.get(unitId);
    if (at) {
      at.x = x;
      at.y = y;
      at.teamHex = teamHex;
    } else {
      this.drawn.set(unitId, { x, y, teamHex });
    }
    this.trails.start(now, { unitId, socket: "applicator", variant: RIBBON.gloss, halfWidth: 0, record: 0.1, fade: 0, window: 0.35, teamHex, accentHex: LUX_CHAMPAGNE, intensity: 0, tag: tipRecordTag(unitId), hidden: true });
    // PIP's ring light comes up while a shot winds up.
    const windup = this.rangedWindups.get(unitId);
    const charge = windup && now - windup.seen < 0.05 ? 1 : 0;
    const dashing = now - (this.dashSeenAt.get(unitId) ?? -Infinity) < DASH_AFTERGLOW;
    this.trails.start(now, {
      unitId,
      socket: "ponytail",
      variant: RIBBON.fibre,
      halfWidth: dashing ? 0.09 : 0.04,
      record: 0.1,
      fade: 0.25,
      window: dashing ? 0.5 : 0.24,
      teamHex,
      accentHex: LUX_CHAMPAGNE,
      intensity: dashing ? 1.7 : 1.15,
      tag: 7000 + unitId,
      minLength: 1.0,
    });
    this.meshes.emit("glyphs", now, 0.1, 0, 0, 0, teamHex, LUX_CHAMPAGNE, {
      ...onSocket(unitId, "pip", x, LUX_SOCKET_HEIGHT.pip, y),
      billboard: true,
      sx0: 0.105 + 0.07 * charge,
      p1: GLYPH.ring,
      p2: 1.25 + 0.6 * charge,
      p3: 1,
      ex1: 2.6,
      ex3: 1,
      tag: 7500 + unitId,
    });
  }

  onProgramHit(now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, shapeKind: string | undefined, isUltimate: boolean): void {
    programHit(this, now, targetId, tx, th, ty, dx, dy, teamHex, shapeKind, isUltimate);
  }

  uplinkChannel(now: number, ch: ActiveUplinkChannel, mote: boolean): void {
    uplinkChannel(this, now, ch, mote);
  }

  uplinkTransition(now: number, tr: UplinkTransition): void {
    if (tr.kind === "depart") uplinkDepart(this, now, tr.x, tr.y, tr.teamColor);
    else if (tr.kind === "arrive") uplinkArrive(this, now, tr.x, tr.y, tr.teamColor);
    else uplinkBreak(this, now, tr.x, tr.y);
  }

  onTakeHit(now: number, unitId: number, sx: number, sh: number, sy: number, dx: number, dy: number, attackerHex: number, heavy: boolean): void {
    takeHit(this, now, unitId, sx, sh, sy, dx, dy, attackerHex, heavy);
  }

  onKill(now: number, vx: number, vy: number, teamHex: number): void {
    kill(this, now, vx, vy, teamHex);
  }

  onDeath(now: number, sx: number, sy: number, teamHex: number): void {
    death(this, now, sx, sy, teamHex);
  }

  /** Re-entry on the base pad is the arrival of a teleport, and her ring light coming back on. */
  onRespawn(now: number, bx: number, by: number, teamHex: number): void {
    uplinkArrive(this, now, bx, by, teamHex);
    reentry(this, now, bx, by, teamHex);
  }

  update(now: number, camera: THREE.PerspectiveCamera): number {
    if (!this.warmup.done) {
      // The spark program is instanced and cannot share the warm-up triangle: one spark far below the road draws it.
      this.host.sparks.emit(now, SparkKind.Ember, 0, -80, 0, 0, 0, 0, 0xffffff, 0.01, 0.05, 0.1);
      this.warmup.step();
    }
    for (const [id, shot] of this.shots) {
      if (now - shot.seen < SHOT_GONE) continue;
      lineEnd(this, now, shot.sx, shot.sh, shot.sy, shot.x, shot.h, shot.y, shot.teamHex);
      this.shots.delete(id);
    }
    const live = this.meshes.step(now, this.host.budgetScale, camera, true);
    this.trails.update(now, camera);
    this.ghosts.update(now);
    return live + this.trails.liveCount;
  }

  dispose(): void {
    this.warmup.dispose();
    this.ghosts.dispose();
    this.trails.dispose();
    this.meshes.dispose();
  }
}
