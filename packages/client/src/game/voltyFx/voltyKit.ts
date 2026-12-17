// VOLTY's effects as a kit for the effect manager (`heroFx/registry.ts`): sticker graphics in his sponsor's black, white and
// pale lime, thrown from a foam can. Which of his modules draws which beat.
import * as THREE from "three";
import type { HeroFxKit } from "../heroFx/heroKit.ts";
import { basicHit, basicMeleeRelease, basicMeleeWindup, basicPrep, basicRangedRelease } from "./basicAttackFx.ts";
import {
  circleAnticipation,
  circleRelease,
  coneAnticipation,
  coneRelease,
  dashFrame,
  dashLaunch,
  dashPeak,
  lineAnticipation,
  lineRelease,
  targetAnticipation,
  targetRelease,
} from "./castFx.ts";
import { VOLTY_CUT_IN } from "./cutInLook.ts";
import { VOLTY_POOLS } from "./fizz.ts";
import { selfAnticipation, selfRelease } from "./selfFx.ts";
import { death, kill, programHit, projectileFrame, takeHit, uplinkArrive, uplinkBreak, uplinkChannel, uplinkDepart, uplinkMoteInterval } from "./stateFx.ts";

/** The can's mouth: the socket the shots leave from. */
const MUZZLE_BONE = "socket_hand_r";
const can = new THREE.Vector3();

export const VOLTY_KIT: HeroFxKit = {
  prepBone: MUZZLE_BONE,
  cutIn: VOLTY_CUT_IN,
  pools: VOLTY_POOLS,
  basicPrep,
  basicRangedRelease,
  basicMeleeWindup,
  basicMeleeRelease,
  basicHit,
  castAnticipation(fx, now, cast) {
    if (cast.kind === "self" || cast.ultimate) selfAnticipation(fx, now, cast.shape, cast.ultimate);
    else if (cast.kind === "move") dashLaunch(fx, now, cast.shape, cast.dashLength);
    else if (cast.kind === "line") lineAnticipation(fx, now, cast.shape);
    else if (cast.kind === "cone") coneAnticipation(fx, now, cast.shape);
    else if (cast.kind === "circle") circleAnticipation(fx, now, cast.shape);
    else if (cast.kind === "target") targetAnticipation(fx, now, cast.shape);
  },
  castRelease(fx, now, cast) {
    if (cast.kind === "self" || cast.ultimate) selfRelease(fx, now, cast.shape, cast.ultimate);
    else if (cast.kind === "move") dashPeak(fx, now, cast.shape);
    else if (cast.kind === "line") lineRelease(fx, now, cast.shape);
    else if (cast.kind === "cone") coneRelease(fx, now, cast.shape);
    else if (cast.kind === "circle") circleRelease(fx, now, cast.shape);
    else if (cast.kind === "target") targetRelease(fx, now, cast.shape);
  },
  projectileFrame,
  dashFrame,
  programHit,
  uplinkMoteInterval,
  uplinkChannel(fx, now, ch, boneWorld, mote) {
    // The fizz leaks from the can he is shaking; without the bone it rises from his belly.
    if (boneWorld(ch.unitId, MUZZLE_BONE, can)) uplinkChannel(fx, now, ch, can.x, can.y, can.z, mote);
    else uplinkChannel(fx, now, ch, ch.x, 0.9, ch.y, mote);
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
