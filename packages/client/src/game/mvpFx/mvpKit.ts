// MVP's effects as a kit for the effect manager (`heroFx/heroKit.ts`): her four pooled shapes and which of her
// modules draws which beat. The build's gear bolt and hand ribbons stay; her kit draws around them.
import type { HeroFxKit } from "../heroFx/heroKit.ts";
import { makeGroundSealGeo } from "../sudoFx/geometries.ts";
import { basicHit, basicMeleeRelease, basicMeleeWindup, basicPrep, basicRangedRelease } from "./basicAttackFx.ts";
import { circleAnticipation, circleRelease, coneAnticipation, coneRelease, lineAnticipation, lineRelease, programHit, shotFlight, targetAnticipation, targetRelease } from "./castFx.ts";
import { MVP_POOL } from "./draw.ts";
import { makeAnnulusGeo, makeStripGeo } from "./geometries.ts";
import { death, kill, takeHit } from "./reactionFx.ts";
import { MVP_GEAR_FRAG, MVP_RACK_FRAG, MVP_RING_FRAG, MVP_SEAL_FRAG } from "./shaders.ts";
import { dashFrame, dashLanding, dashLaunch, selfAnticipation, selfRelease } from "./stageFx.ts";
import { uplinkArrive, uplinkBreak, uplinkChannel, uplinkDepart, uplinkMoteInterval } from "./uplinkFx.ts";

export const MVP_KIT: HeroFxKit = {
  prepBone: "socket_hand_r",
  cutIn: {
    // A crop of her illustration.
    artUrl: () => new URL("../../../../../art/vfx/gen/mvp/cutin_mvp.webp", import.meta.url).href,
    tag: "MVP // LIVE DEMO",
    focus: "42% 30%",
    accent: "#ebc76a",
  },
  pools: {
    [MVP_POOL.seals]: { geometry: makeGroundSealGeo, fragment: MVP_SEAL_FRAG, count: 14, renderOrder: 6.5, noise: false },
    [MVP_POOL.rings]: { geometry: makeAnnulusGeo, fragment: MVP_RING_FRAG, count: 16, renderOrder: 8.7, noise: false },
    [MVP_POOL.racks]: { geometry: makeStripGeo, fragment: MVP_RACK_FRAG, count: 40, renderOrder: 8.85, noise: false },
    [MVP_POOL.gears]: { geometry: makeGroundSealGeo, fragment: MVP_GEAR_FRAG, count: 28, renderOrder: 9.0, noise: false },
  },
  basicPrep,
  basicRangedRelease,
  basicMeleeWindup,
  basicMeleeRelease,
  basicHit,
  castAnticipation(fx, now, cast) {
    const c = cast.shape;
    if (cast.kind === "self" || cast.ultimate) selfAnticipation(fx, now, c.unitId, c.ox, c.oy, c.teamHex, c.windup, cast.ultimate);
    else if (cast.kind === "move") dashLaunch(fx, now, c.unitId, c.ox, c.oy, c.ux, c.uy, c.yaw, cast.dashLength, c.windup, c.teamHex, cast.sourceRoot);
    else if (cast.kind === "line") lineAnticipation(fx, now, c);
    else if (cast.kind === "cone") coneAnticipation(fx, now, c);
    else if (cast.kind === "circle") circleAnticipation(fx, now, c);
    else if (cast.kind === "target") targetAnticipation(fx, now, c);
  },
  castRelease(fx, now, cast) {
    const c = cast.shape;
    if (cast.kind === "self" || cast.ultimate) selfRelease(fx, now, c.unitId, c.ox, c.oy, c.radius, c.teamHex, cast.ultimate);
    else if (cast.kind === "move") dashLanding(fx, now, c.ox, c.oy, c.ux, c.uy, cast.dashLength, c.teamHex);
    else if (cast.kind === "line") lineRelease(fx, now, c);
    else if (cast.kind === "cone") coneRelease(fx, now, c);
    else if (cast.kind === "circle") circleRelease(fx, now, c);
    else if (cast.kind === "target") targetRelease(fx, now, c);
  },
  projectileFrame: (fx, now, id, _sx, _sy, x, h, y, ux, uy, teamHex, shed) => shotFlight(fx, now, id, x, h, y, ux, uy, teamHex, shed),
  dashFrame,
  programHit: (fx, now, targetId, tx, th, ty, dx, dy, teamHex, _shape, ultimate) => programHit(fx, now, targetId, tx, th, ty, dx, dy, teamHex, ultimate),
  uplinkMoteInterval,
  uplinkChannel: (fx, now, ch, _boneWorld, mote) => uplinkChannel(fx, now, ch, mote),
  uplinkTransition(fx, now, tr) {
    if (tr.kind === "depart") uplinkDepart(fx, now, tr.x, tr.y, tr.teamColor);
    else if (tr.kind === "arrive") uplinkArrive(fx, now, tr.x, tr.y, tr.teamColor);
    else if (tr.kind === "break") uplinkBreak(fx, now, tr.x, tr.y, tr.teamColor);
  },
  takeHit,
  kill,
  death,
  // Re-entry on the base pad: she is wound up again.
  respawn: uplinkArrive,
};
