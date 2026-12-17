// HALO's effects as a kit for the effect manager (`heroFx/heroKit.ts`): his own pools and which of his modules
// draws which beat.
import * as THREE from "three";
import type { HeroFxKit } from "../heroFx/heroKit.ts";
import { basicHit, basicMeleeRelease, basicMeleeWindup, basicPrep, basicRangedRelease, basicShotFrame } from "./basicAttackFx.ts";
import { coneAnticipation, coneRelease } from "./coneFx.ts";
import { HALO_POOLS } from "./draw.ts";
import { dropAnticipation, dropRelease } from "./dropFx.ts";
import { encoreAnticipation, encorePeak } from "./encoreFx.ts";
import { lineAnticipation, lineRelease, shotFlight } from "./lineFx.ts";
import { lockAnticipation, lockRelease } from "./lockFx.ts";
import { programHit } from "./programHitFx.ts";
import { death, kill, takeHit } from "./reactionFx.ts";
import { slideFrame, slideLaunch, slidePeak } from "./slideFx.ts";
import { uplinkArrive, uplinkBreak, uplinkChannel, uplinkDepart, uplinkMoteInterval } from "./uplinkFx.ts";
import { atMic, countIn } from "./countInFx.ts";
import { micFrame } from "./micFx.ts";

const micHead = new THREE.Vector3();

export const HALO_KIT: HeroFxKit = {
  prepBone: "socket_hand_r",
  cutIn: {
    // A crop of his illustration.
    artUrl: () => new URL("../../../../../art/vfx/gen/halo/cutin_halo.webp", import.meta.url).href,
    tag: "HALO // ENCORE",
    focus: "42% 50%",
    accent: "#6f8dff",
  },
  pools: HALO_POOLS,
  basicPrep,
  basicRangedRelease,
  basicMeleeWindup,
  basicMeleeRelease,
  basicHit,
  basicShotFrame,
  figureFrame: micFrame,
  // His shot is the sine pulse, his hand trails are the mic's ribbon, his re-entry is the lights coming on.
  replaces: ["shotBolt", "handTrails", "respawnColumn"],
  castAnticipation(fx, now, cast) {
    const c = cast.shape;
    countIn(fx, now, c, cast.kind, cast.ultimate);
    if (cast.kind === "self" || cast.ultimate) encoreAnticipation(fx, now, c.unitId, c.ox, c.oy, c.teamHex, c.windup, cast.ultimate);
    else if (cast.kind === "move") slideLaunch(fx, now, c, cast.sourceRoot);
    else if (cast.kind === "line") lineAnticipation(fx, now, c);
    else if (cast.kind === "cone") coneAnticipation(fx, now, c);
    else if (cast.kind === "circle") dropAnticipation(fx, now, c);
    else if (cast.kind === "target") lockAnticipation(fx, now, c);
  },
  castRelease(fx, now, cast) {
    const c = atMic(cast.shape, now);
    if (cast.kind === "self" || cast.ultimate) encorePeak(fx, now, c.unitId, c.ox, c.oy, c.radius, c.teamHex, cast.ultimate);
    else if (cast.kind === "move") slidePeak(fx, now, c, cast.dashLength, cast.sourceRoot);
    else if (cast.kind === "line") lineRelease(fx, now, c);
    else if (cast.kind === "cone") coneRelease(fx, now, c);
    else if (cast.kind === "circle") dropRelease(fx, now, c);
    else if (cast.kind === "target") lockRelease(fx, now, c);
  },
  projectileFrame: shotFlight,
  dashFrame: slideFrame,
  programHit,
  uplinkMoteInterval,
  uplinkChannel(fx, now, ch, boneWorld, mote) {
    uplinkChannel(fx, now, ch, boneWorld, mote, micHead);
  },
  uplinkTransition(fx, now, tr) {
    if (tr.kind === "depart") uplinkDepart(fx, now, tr.x, tr.y, tr.teamColor);
    else if (tr.kind === "arrive") uplinkArrive(fx, now, tr.x, tr.y, tr.teamColor);
    else if (tr.kind === "break") uplinkBreak(fx, now, tr.x, tr.y, tr.teamColor);
  },
  takeHit,
  kill,
  death,
  // Re-entry on the base pad is the lights coming back on.
  respawn: uplinkArrive,
};
