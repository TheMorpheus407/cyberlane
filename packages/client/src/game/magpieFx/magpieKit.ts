// MAGPIE's effects as a kit for the effect manager: her own pools and which of her modules draws which beat.
import * as THREE from "three";
import type { HeroFxKit } from "../heroFx/heroKit.ts";
import { makeGroundSealGeo } from "../sudoFx/geometries.ts";
import { basicHit, basicMeleeRelease, basicMeleeWindup, basicPrep, basicRangedRelease } from "./basicAttackFx.ts";
import { coneAnticipation, coneRelease, lineAnticipation, lineRelease, shotFlight, slamAnticipation, slamRelease, trapAnticipation, trapRelease } from "./castFx.ts";
import { makeGearGeo, makeJawGeo, makeSawGeo, makeShardGeo } from "./geometries.ts";
import { GROUND_FRAG } from "./groundShader.ts";
import { dashFrame, dashLaunch, dashPeak, roarAnticipation, roarRelease } from "./moveFx.ts";
import { POOL } from "./palette.ts";
import { arrive, death, kill, programHit, takeHit, uplinkChannel, uplinkMoteInterval, uplinkTransition } from "./reactionFx.ts";
import { SCRAP_FRAG } from "./scrapShader.ts";

const scratch = new THREE.Vector3();

export const MAGPIE_KIT: HeroFxKit = {
  prepBone: "socket_hand_r",
  cutIn: {
    artUrl: () => new URL("../../../../../art/ui/gen/portraits/magpie.webp", import.meta.url).href,
    tag: "MAGPIE // SAY HELLO, DOLORES",
    focus: "50% 14%",
  },
  pools: {
    [POOL.saw]: { geometry: makeSawGeo, fragment: SCRAP_FRAG, count: 14, renderOrder: 8.7, noise: true },
    [POOL.gear]: { geometry: makeGearGeo, fragment: SCRAP_FRAG, count: 16, renderOrder: 8.9, noise: true },
    [POOL.jaw]: { geometry: makeJawGeo, fragment: SCRAP_FRAG, count: 6, renderOrder: 8.6, noise: true },
    [POOL.shard]: { geometry: makeShardGeo, fragment: SCRAP_FRAG, count: 28, renderOrder: 8.8, noise: true },
    [POOL.ground]: { geometry: makeGroundSealGeo, fragment: GROUND_FRAG, count: 14, renderOrder: 6.45, noise: true },
  },
  basicPrep,
  basicRangedRelease,
  basicMeleeWindup,
  basicMeleeRelease,
  basicHit,
  castAnticipation(fx, now, cast) {
    const c = cast.shape;
    if (cast.kind === "self" || cast.ultimate) roarAnticipation(fx, now, c.unitId, c.ox, c.oy, c.teamHex, c.windup, cast.ultimate);
    if (cast.kind === "move") dashLaunch(fx, now, c.unitId, c.ox, c.oy, c.ux, c.uy, c.yaw, cast.dashLength, c.windup, c.teamHex, cast.sourceRoot);
    else if (cast.kind === "line") lineAnticipation(fx, now, c);
    else if (cast.kind === "cone") coneAnticipation(fx, now, c);
    else if (cast.kind === "circle") slamAnticipation(fx, now, c);
    else if (cast.kind === "target") trapAnticipation(fx, now, c);
  },
  castRelease(fx, now, cast) {
    const c = cast.shape;
    // An ultimate announces itself with the roar and then lands in the shape it has.
    if (cast.kind === "self" || cast.ultimate) roarRelease(fx, now, c.unitId, c.ox, c.oy, c.radius, c.teamHex, cast.ultimate);
    if (cast.kind === "move") dashPeak(fx, now, c.ox, c.oy, c.ux, c.uy, c.teamHex);
    else if (cast.kind === "line") lineRelease(fx, now, c);
    else if (cast.kind === "cone") coneRelease(fx, now, c);
    else if (cast.kind === "circle") slamRelease(fx, now, c);
    else if (cast.kind === "target") trapRelease(fx, now, c);
  },
  projectileFrame: shotFlight,
  dashFrame,
  programHit,
  uplinkMoteInterval,
  uplinkChannel(fx, now, ch, boneWorld, mote) {
    uplinkChannel(fx, now, ch, boneWorld, mote, scratch);
  },
  uplinkTransition,
  takeHit,
  kill,
  death,
  respawn: arrive,
};
