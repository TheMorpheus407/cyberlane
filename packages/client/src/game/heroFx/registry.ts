// The figures whose abilities are drawn by a kit of their own. A figure not listed here keeps the shared
// `figureFx` profiles and the build's muzzle and cast bursts.
import { AFK_KIT } from "../afkFx/afkKit.ts";
import { HALO_KIT } from "../haloFx/haloKit.ts";
import { HUSH_KIT } from "../hushFx/hushKit.ts";
import { LUX_KIT } from "../luxFx/luxKit.ts";
import { MAGPIE_KIT } from "../magpieFx/magpieKit.ts";
import { MVP_KIT } from "../mvpFx/mvpKit.ts";
import { OMA_KIT } from "../omaFx/omaKit.ts";
import { OPAL_KIT } from "../opalFx/opalKit.ts";
import { SUDO_KIT } from "../sudoFx/sudoKit.ts";
import { VOLTY_KIT } from "../voltyFx/voltyKit.ts";
import type { HeroFxKit, SharedEffect } from "./heroKit.ts";

export const HERO_FX_KITS: Readonly<Record<string, HeroFxKit>> = {
  sudo: SUDO_KIT,
  afk: AFK_KIT,
  halo: HALO_KIT,
  hush: HUSH_KIT,
  magpie: MAGPIE_KIT,
  mvp: MVP_KIT,
  oma: OMA_KIT,
  opal: OPAL_KIT,
  lux: LUX_KIT,
  volty: VOLTY_KIT,
};

/** True when the figure's kit draws its own version of this shared effect, so the build's is left out. */
export function heroKitReplaces(figureId: string | null | undefined, effect: SharedEffect): boolean {
  return heroFxKitOf(figureId)?.replaces?.includes(effect) ?? false;
}

export function heroFxKitOf(figureId: string | null | undefined): HeroFxKit | null {
  return figureId ? (HERO_FX_KITS[figureId] ?? null) : null;
}
