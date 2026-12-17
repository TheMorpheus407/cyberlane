// AFK's effects as a kit for the effect manager: which of his modules draws which beat, and the pools he brings.
import type { HeroFxKit } from "../heroFx/heroKit.ts";
import { basicHit, basicMeleeRelease, basicMeleeWindup, basicPrep, basicRangedRelease } from "./basicAttack.ts";
import { circleAnticipation, circleRelease, coneAnticipation, coneRelease, lineAnticipation, lineRelease, shotFlight, targetAnticipation, targetRelease } from "./casts.ts";
import { KEYCAPS, PIXELS, PLATES, RAILS } from "./palette.ts";
import { arrive, death, kill, programHit, takeHit, uplinkChannel, uplinkMoteInterval, uplinkTransition } from "./reactions.ts";
import { dashFrame, dashLaunch, selfAnticipation, selfRelease } from "./selfDash.ts";
import { AFK_KEYCAP_FRAG, AFK_PIXEL_FRAG, AFK_PLATE_FRAG, AFK_RAIL_FRAG } from "./shaders.ts";
import { makeKeycapGeo, makePlateGeo, makeRailGeo } from "./shapes.ts";

function cutInArtUrl(): string {
  return new URL("../../../../../art/vfx/gen/afk/cutin_afk.webp", import.meta.url).href;
}

export const AFK_KIT: HeroFxKit = {
  prepBone: "socket_muzzle",
  cutIn: { artUrl: cutInArtUrl, tag: "AFK // AUTORUN" },
  pools: {
    // Ground plates lie under the figures' rings in draw order; the rest is drawn with the shared strokes.
    [PLATES]: { geometry: makePlateGeo, fragment: AFK_PLATE_FRAG, count: 28, renderOrder: 8.6, noise: false },
    [PIXELS]: { geometry: makePlateGeo, fragment: AFK_PIXEL_FRAG, count: 14, renderOrder: 6.5, noise: false },
    [RAILS]: { geometry: makeRailGeo, fragment: AFK_RAIL_FRAG, count: 30, renderOrder: 8.9, noise: false },
    [KEYCAPS]: { geometry: makeKeycapGeo, fragment: AFK_KEYCAP_FRAG, count: 20, renderOrder: 9.0, noise: false },
  },
  basicPrep,
  basicRangedRelease,
  basicMeleeWindup,
  basicMeleeRelease,
  basicHit,
  castAnticipation(fx, now, cast) {
    const c = cast.shape;
    if (cast.kind === "self" || cast.ultimate) selfAnticipation(fx, now, c, cast.ultimate);
    else if (cast.kind === "move") dashLaunch(fx, now, c, cast.sourceRoot);
    else if (cast.kind === "line") lineAnticipation(fx, now, c);
    else if (cast.kind === "cone") coneAnticipation(fx, now, c);
    else if (cast.kind === "circle") circleAnticipation(fx, now, c);
    else if (cast.kind === "target") targetAnticipation(fx, now, c);
  },
  castRelease(fx, now, cast) {
    const c = cast.shape;
    if (cast.kind === "self" || cast.ultimate) selfRelease(fx, now, c, cast.ultimate);
    else if (cast.kind === "line") lineRelease(fx, now, c);
    else if (cast.kind === "cone") coneRelease(fx, now, c);
    else if (cast.kind === "circle") circleRelease(fx, now, c);
    else if (cast.kind === "target") targetRelease(fx, now, c);
  },
  projectileFrame: shotFlight,
  dashFrame,
  programHit,
  uplinkMoteInterval,
  uplinkChannel,
  uplinkTransition,
  takeHit,
  kill,
  death,
  respawn: arrive,
};
