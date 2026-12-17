// OMA's effects as a kit for the effect manager (`heroFx/registry.ts`): blueprint line work drawn with her cane.
import type { HeroFxKit } from "../heroFx/heroKit.ts";
import { basicHit, basicMeleeRelease, basicMeleeWindup, basicPrep, basicRangedRelease } from "./basicAttackFx.ts";
import { compassAnticipation, compassRelease, markAnticipation, markRelease, sightAnticipation, sightFlight, sightRelease, stampAnticipation, stampRelease } from "./castFx.ts";
import { OMA_POOLS } from "./draft.ts";
import { glideFrame, glideLaunch, glidePeak, plantAnticipation, plantRelease } from "./selfFx.ts";
import { death, kill, programHit, takeHit, uplinkArrive, uplinkBreak, uplinkChannel, uplinkDepart, uplinkMoteInterval } from "./stateFx.ts";

/** Height of the Uplink's spirit level, at her shoulder. */
const LEVEL_HEIGHT = 1.4;

export const OMA_KIT: HeroFxKit = {
  prepBone: "cane_tip",
  // The banner is a crop of her illustration.
  cutIn: { artUrl: () => new URL("../../../../../art/vfx/gen/oma/cutin_oma.webp", import.meta.url).href, tag: "OMA // FINAL INSPECTION" },
  pools: OMA_POOLS,
  basicPrep,
  basicRangedRelease,
  basicMeleeWindup,
  basicMeleeRelease,
  basicHit,
  castAnticipation(fx, now, cast) {
    if (cast.kind === "self" || cast.ultimate) plantAnticipation(fx, now, cast.shape, cast.ultimate);
    else if (cast.kind === "move") glideLaunch(fx, now, cast.shape, cast.dashLength, cast.sourceRoot);
    else if (cast.kind === "line") sightAnticipation(fx, now, cast.shape);
    else if (cast.kind === "cone") compassAnticipation(fx, now, cast.shape);
    else if (cast.kind === "circle") stampAnticipation(fx, now, cast.shape);
    else if (cast.kind === "target") markAnticipation(fx, now, cast.shape);
  },
  castRelease(fx, now, cast) {
    if (cast.kind === "self" || cast.ultimate) plantRelease(fx, now, cast.shape, cast.ultimate);
    else if (cast.kind === "move") glidePeak(fx, now, cast.shape);
    else if (cast.kind === "line") sightRelease(fx, now, cast.shape);
    else if (cast.kind === "cone") compassRelease(fx, now, cast.shape);
    else if (cast.kind === "circle") stampRelease(fx, now, cast.shape);
    else if (cast.kind === "target") markRelease(fx, now, cast.shape);
  },
  projectileFrame: sightFlight,
  dashFrame: glideFrame,
  programHit,
  uplinkMoteInterval,
  uplinkChannel(fx, now, ch, _boneWorld, mote) {
    uplinkChannel(fx, now, ch, LEVEL_HEIGHT, mote);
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
