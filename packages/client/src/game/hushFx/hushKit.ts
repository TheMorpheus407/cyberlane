// HUSH's effects as a kit for the effect manager (`heroFx/heroKit.ts`): his pooled shapes and which module draws
// which beat. Programs are not tied to figures, so his casts are told apart by their shape (line, cone, area,
// target, move, self).
import * as THREE from "three";
import type { HeroFxKit } from "../heroFx/heroKit.ts";
import { areaAnticipation, areaRelease } from "./areaFx.ts";
import { basicHit, basicMeleeRelease, basicMeleeWindup, basicPrep, basicRangedRelease, basicRangedWindup, basicShotFlight } from "./basicAttackFx.ts";
import { coneAnticipation, coneRelease } from "./coneFx.ts";
import { HUSH_CUT_IN } from "./cutInLook.ts";
import { dashFrame, dashLaunch, dashRelease } from "./dashFx.ts";
import { lineAnticipation, lineRelease, shotFlight } from "./lineFx.ts";
import { HUSH_POOLS } from "./pools.ts";
import { death, kill, programHit, takeHit } from "./reactionFx.ts";
import { selfCastAnticipation, selfCastRelease } from "./selfCastFx.ts";
import { targetAnticipation, targetRelease } from "./targetFx.ts";
import { uplinkArrive, uplinkBreak, uplinkChannel, uplinkDepart, uplinkFocus, uplinkMoteInterval } from "./uplinkFx.ts";

const focus = new THREE.Vector3();

export const HUSH_KIT: HeroFxKit = {
  // The muzzle at the front of his right forearm; a figure without that socket answers with its right hand.
  prepBone: "socket_emitter",
  cutIn: HUSH_CUT_IN,
  pools: HUSH_POOLS,
  // He draws his shot, his strokes, his re-entry, his impacts and the exact outline of his casts himself.
  replaces: ["shotBolt", "handTrails", "respawnColumn", "basicImpact", "telegraphFill"],

  basicPrep,
  // Both of his wind-ups need where he stands and his combo step: they are drawn in `basicWindupStart`.
  basicMeleeWindup() {},
  basicWindupStart(fx, now, unitId, melee, ox, oy, dx, dy, teamHex, comboStep, releaseIn) {
    if (melee) basicMeleeWindup(fx, now, unitId, ox, oy, dx, dy, teamHex, comboStep, releaseIn);
    else basicRangedWindup(fx, now, unitId, ox, oy, dx, dy, teamHex, comboStep, releaseIn);
  },
  basicRangedRelease,
  basicMeleeRelease,
  basicShotFrame: basicShotFlight,
  basicHit,

  castAnticipation(fx, now, cast) {
    const c = cast.shape;
    if (cast.kind === "self" || cast.ultimate) selfCastAnticipation(fx, now, c.unitId, c.ox, c.oy, c.teamHex, c.windup, cast.ultimate);
    else if (cast.kind === "move") dashLaunch(fx, now, cast);
    else if (cast.kind === "line") lineAnticipation(fx, now, c);
    else if (cast.kind === "cone") coneAnticipation(fx, now, c);
    else if (cast.kind === "circle") areaAnticipation(fx, now, c);
    else if (cast.kind === "target") targetAnticipation(fx, now, c);
  },
  castRelease(fx, now, cast) {
    const c = cast.shape;
    if (cast.kind === "self" || cast.ultimate) selfCastRelease(fx, now, c.unitId, c.ox, c.oy, c.radius, c.teamHex, cast.ultimate);
    else if (cast.kind === "move") dashRelease(fx, now, cast);
    else if (cast.kind === "line") lineRelease(fx, now, c);
    else if (cast.kind === "cone") coneRelease(fx, now, c);
    else if (cast.kind === "circle") areaRelease(fx, now, c);
    else if (cast.kind === "target") targetRelease(fx, now, c);
  },
  projectileFrame: shotFlight,
  dashFrame,
  programHit,

  uplinkMoteInterval,
  uplinkChannel(fx, now, ch, boneWorld, mote) {
    uplinkFocus(ch, boneWorld, focus);
    uplinkChannel(fx, now, ch, focus, mote);
  },
  uplinkTransition(fx, now, tr) {
    if (tr.kind === "depart") uplinkDepart(fx, now, tr.x, tr.y, tr.teamColor);
    else if (tr.kind === "arrive") uplinkArrive(fx, now, tr.x, tr.y, tr.teamColor);
    else uplinkBreak(fx, now, tr.x, tr.y, tr.teamColor);
  },

  takeHit,
  kill,
  death,
  respawn: uplinkArrive,
};
