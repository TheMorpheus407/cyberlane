// OPAL's effects as a kit for the effect manager (`heroFx/heroKit.ts`): her own shapes (`pools.ts`) and which of
// her modules draws which beat. Her mist sheds at its own pace: a dot behind a line shot every 0.05 s, behind her
// glide every 0.04 s, so she keeps that pacing here instead of the manager's.
import type { HeroFxKit } from "../heroFx/heroKit.ts";
import { circleAnticipation, circleRelease, coneAnticipation, coneRelease } from "./areaFx.ts";
import { basicHit, basicMeleeRelease, basicPrep, basicRangedRelease } from "./basicAttackFx.ts";
import { OPAL_CUT_IN } from "./cutInLook.ts";
import { lineAnticipation, lineFlight, lineRelease } from "./lineFx.ts";
import { OPAL_POOLS } from "./pools.ts";
import { dashAnticipation, dashFrame, dashRelease, selfAnticipation, selfRelease, targetAnticipation, targetRelease } from "./presentFx.ts";
import { death, kill, programHit, takeHit } from "./reactionFx.ts";
import { uplinkArrive, uplinkBreak, uplinkChannel, uplinkDepart, uplinkMoteInterval } from "./uplinkFx.ts";

/** Line shots in flight: where each was first seen, when it was last seen and last shed a mist dot. */
const shots = new Map<number, { sx: number; sy: number; seen: number; shed: number }>();
const dashEmitAt = new Map<number, number>();

export const OPAL_KIT: HeroFxKit = {
  /** The atomiser in her right hand. */
  prepBone: "socket_hand_r",
  cutIn: OPAL_CUT_IN,
  pools: OPAL_POOLS,
  basicPrep,
  basicRangedRelease(fx, now, _unitId, _ox, _oy, mx, mh, my, dx, dy, teamHex, comboStep) {
    basicRangedRelease(fx, now, mx, mh, my, dx, dy, teamHex, comboStep);
  },
  // Nothing is drawn and nothing moves in her melee wind-up: the cut comes out of stillness.
  basicMeleeWindup() {},
  basicMeleeRelease(fx, now, _unitId, ox, oy, dx, dy, teamHex, comboStep) {
    basicMeleeRelease(fx, now, ox, oy, dx, dy, teamHex, comboStep);
  },
  basicHit(fx, now, targetId, tx, th, ty, dx, dy, teamHex, comboStep, melee) {
    basicHit(fx, now, targetId, tx, th, ty, dx, dy, teamHex, comboStep, melee);
  },
  castAnticipation(fx, now, cast) {
    const c = cast.shape;
    if (cast.kind === "self" || cast.ultimate) selfAnticipation(fx, now, c, cast.ultimate);
    else if (cast.kind === "move") dashAnticipation(fx, now, c, cast.dashLength, cast.sourceRoot);
    else if (cast.kind === "line") lineAnticipation(fx, now, c);
    else if (cast.kind === "cone") coneAnticipation(fx, now, c);
    else if (cast.kind === "circle") circleAnticipation(fx, now, c);
    else if (cast.kind === "target") targetAnticipation(fx, now, c);
  },
  castRelease(fx, now, cast) {
    const c = cast.shape;
    if (cast.kind === "self" || cast.ultimate) selfRelease(fx, now, c, cast.ultimate);
    else if (cast.kind === "move") dashRelease(fx, now, c, cast.dashLength, cast.sourceRoot);
    else if (cast.kind === "line") lineRelease(fx, now, c);
    else if (cast.kind === "cone") coneRelease(fx, now, c);
    else if (cast.kind === "circle") circleRelease(fx, now, c);
    else if (cast.kind === "target") targetRelease(fx, now, c);
  },
  projectileFrame(fx, now, projId, _sx, _sy, x, h, y, ux, uy, teamHex) {
    let shot = shots.get(projId);
    if (!shot || now - shot.seen > 0.3) {
      shot = { sx: x, sy: y, seen: now, shed: 0 };
      shots.set(projId, shot);
    }
    shot.seen = now;
    const shed = now - shot.shed >= 0.05;
    if (shed) shot.shed = now;
    lineFlight(fx, now, projId, shot.sx, shot.sy, x, h, y, ux, uy, teamHex, shed);
  },
  dashFrame(fx, now, unitId, x, y, ux, uy) {
    const emit = now - (dashEmitAt.get(unitId) ?? 0) >= 0.04;
    if (emit) dashEmitAt.set(unitId, now);
    dashFrame(fx, now, unitId, x, y, ux, uy, emit);
  },
  programHit,
  uplinkMoteInterval,
  uplinkChannel(fx, now, ch, _boneWorld, mote) {
    uplinkChannel(fx, now, ch, mote);
  },
  uplinkTransition(fx, now, tr) {
    if (tr.kind === "depart") uplinkDepart(fx, now, tr.x, tr.y, tr.teamColor);
    else if (tr.kind === "arrive") uplinkArrive(fx, now, tr.x, tr.y, tr.teamColor);
    else uplinkBreak(fx, now, tr.x, tr.y, tr.teamColor);
  },
  takeHit,
  kill,
  death,
  // Re-entry on the base pad is the arrival of a teleport.
  respawn: uplinkArrive,
};
