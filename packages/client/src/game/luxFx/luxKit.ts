// LUX's effects as a kit for the effect manager (`heroFx/heroKit.ts`). She keeps more per match than pools (meshes
// that ride her sockets, ribbons, an afterimage of her own, memory per unit), so her kit is a stage
// (`luxFxManager.ts`) and every beat is handed to the stage of the manager that calls it.
import type { HeroFxKit } from "../heroFx/heroKit.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { LUX_CUT_IN } from "./cutInLook.ts";
import { LuxFxManager } from "./luxFxManager.ts";
import { LUX_SOCKETS } from "./sockets.ts";
import { uplinkMoteInterval } from "./uplinkFx.ts";

/** Her stage in each match, by the manager it belongs to. */
const stages = new WeakMap<FxKit, LuxFxManager>();

export const LUX_KIT: HeroFxKit = {
  prepBone: LUX_SOCKETS.applicator[0],
  cutIn: LUX_CUT_IN,
  pools: {},
  stage(scene, host, boneWorld) {
    const stage = new LuxFxManager(scene, host, boneWorld);
    stages.set(host, stage);
    return stage;
  },
  basicPrep(fx, now, unitId, mx, mh, my, _teamHex, progress) {
    stages.get(fx)?.onBasicPrep(now, unitId, mx, mh, my, progress);
  },
  basicRangedRelease(fx, now, unitId, ox, oy, mx, mh, my, dx, dy, teamHex, comboStep) {
    stages.get(fx)?.onBasicRangedRelease(now, unitId, ox, oy, mx, mh, my, dx, dy, teamHex, comboStep);
  },
  basicMeleeWindup(fx, now, unitId, dx, dy, releaseIn) {
    stages.get(fx)?.onBasicMeleeWindup(now, unitId, dx, dy, releaseIn);
  },
  basicWindupFrame(fx, now, unitId, melee, releaseIn) {
    stages.get(fx)?.onBasicWindupFrame(now, unitId, melee, releaseIn);
  },
  basicMeleeRelease(fx, now, unitId, ox, oy, dx, dy, _teamHex, comboStep) {
    stages.get(fx)?.onBasicMeleeRelease(now, unitId, ox, oy, dx, dy, comboStep);
  },
  basicHit(fx, now, targetId, tx, th, ty, dx, dy, teamHex, comboStep, melee) {
    stages.get(fx)?.onBasicHit(now, targetId, tx, th, ty, dx, dy, teamHex, comboStep, melee);
  },
  castAnticipation(fx, now, cast) {
    stages.get(fx)?.castAnticipation(now, cast);
  },
  castRelease(fx, now, cast) {
    stages.get(fx)?.castRelease(now, cast);
  },
  // Her beam keeps its own account of a shot (first height, end of flight), so only the shot's position is passed on.
  projectileFrame(fx, now, projId, _sx, _sy, x, h, y, ux, uy, teamHex) {
    stages.get(fx)?.onProgramProjectileFrame(now, projId, x, h, y, ux, uy, teamHex);
  },
  dashFrame(fx, now, unitId, x, y, ux, uy) {
    stages.get(fx)?.onDashFrame(now, unitId, x, y, ux, uy);
  },
  figureFrame(fx, now, unitId, x, y, teamHex) {
    stages.get(fx)?.onFigureFrame(now, unitId, x, y, teamHex);
  },
  programHit(fx, now, targetId, tx, th, ty, dx, dy, teamHex, shapeKind, ultimate) {
    stages.get(fx)?.onProgramHit(now, targetId, tx, th, ty, dx, dy, teamHex, shapeKind, ultimate);
  },
  uplinkMoteInterval,
  uplinkChannel(fx, now, ch, _boneWorld, mote) {
    stages.get(fx)?.uplinkChannel(now, ch, mote);
  },
  uplinkTransition(fx, now, tr) {
    stages.get(fx)?.uplinkTransition(now, tr);
  },
  takeHit(fx, now, unitId, sx, sh, sy, dx, dy, attackerHex, heavy) {
    stages.get(fx)?.onTakeHit(now, unitId, sx, sh, sy, dx, dy, attackerHex, heavy);
  },
  kill(fx, now, vx, vy, teamHex) {
    stages.get(fx)?.onKill(now, vx, vy, teamHex);
  },
  death(fx, now, sx, sy, teamHex) {
    stages.get(fx)?.onDeath(now, sx, sy, teamHex);
  },
  respawn(fx, now, bx, by, teamHex) {
    stages.get(fx)?.onRespawn(now, bx, by, teamHex);
  },
};
