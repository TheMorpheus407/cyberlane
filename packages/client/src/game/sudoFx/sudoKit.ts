// SUDO's effects as a kit for the effect manager: which of her modules draws which beat.
import * as THREE from "three";
import type { HeroFxKit } from "../heroFx/heroKit.ts";
import { basicHit, basicMeleeRelease, basicMeleeWindup, basicPrep, basicRangedRelease } from "./basicAttackFx.ts";
import { dashFrame, dashLaunch, dashPeak } from "./dashFx.ts";
import { eAnticipation, eRelease } from "./eSlamFx.ts";
import { fAnticipation, fRelease } from "./fLockFx.ts";
import { programHit } from "./programHitFx.ts";
import { qAnticipation, qFlight, qRelease } from "./qLanceFx.ts";
import { death, kill, takeHit } from "./reactionFx.ts";
import { sudoCutInArtUrl } from "./textures.ts";
import { selfCastAnticipation, selfCastPeak } from "./ultimateFx.ts";
import { uplinkArrive, uplinkBreak, uplinkChannel, uplinkDepart, uplinkMoteInterval } from "./uplinkFx.ts";
import { wAnticipation, wRelease } from "./wConeFx.ts";

const crown = new THREE.Vector3();
const bone = new THREE.Vector3();

export const SUDO_KIT: HeroFxKit = {
  prepBone: "spring_tail_end",
  cutIn: { artUrl: sudoCutInArtUrl, tag: "SUDO // OVERRIDE" },
  pools: {},
  basicPrep,
  basicRangedRelease,
  basicMeleeWindup,
  basicMeleeRelease,
  basicHit,
  castAnticipation(fx, now, cast) {
    const c = cast.shape;
    if (cast.kind === "self" || cast.ultimate) selfCastAnticipation(fx, now, c.unitId, c.ox, c.oy, c.teamHex, c.windup, cast.ultimate);
    else if (cast.kind === "move") dashLaunch(fx, fx.ghosts, now, c.unitId, c.ox, c.oy, c.ux, c.uy, c.yaw, cast.dashLength, c.windup, c.teamHex, cast.sourceRoot);
    else if (cast.kind === "line") qAnticipation(fx, now, c);
    else if (cast.kind === "cone") wAnticipation(fx, now, c);
    else if (cast.kind === "circle") eAnticipation(fx, now, c);
    else if (cast.kind === "target") fAnticipation(fx, now, c);
  },
  castRelease(fx, now, cast) {
    const c = cast.shape;
    if (cast.kind === "self" || cast.ultimate) selfCastPeak(fx, now, c.unitId, c.ox, c.oy, c.radius, c.teamHex, cast.ultimate);
    else if (cast.kind === "move") dashPeak(fx, now, c.ox, c.oy, c.ux, c.uy, c.teamHex);
    else if (cast.kind === "line") qRelease(fx, now, c);
    else if (cast.kind === "cone") wRelease(fx, now, c);
    else if (cast.kind === "circle") eRelease(fx, now, c);
    else if (cast.kind === "target") fRelease(fx, now, c);
  },
  projectileFrame: qFlight,
  dashFrame,
  programHit,
  uplinkMoteInterval,
  uplinkChannel(fx, now, ch, boneWorld, mote) {
    // The crown sits over her tail tip, drawn toward her so it stays above her head.
    crown.set(ch.x, 2.48, ch.y);
    if (boneWorld(ch.unitId, "spring_tail_end", bone)) {
      crown.set(ch.x * 0.72 + bone.x * 0.28, Math.max(2.38, bone.y + 0.35), ch.y * 0.72 + bone.z * 0.28);
    }
    uplinkChannel(fx, now, ch, crown, mote);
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
