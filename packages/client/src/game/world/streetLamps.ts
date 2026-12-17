import { installedFixture } from "./installedFixture.ts";
import type { LampSite } from "./lampSites.ts";
import type { ModelTier } from "./modelTier.ts";

const file = (tier: ModelTier): string => new URL(`../../../../../art/world/gen/fixtures/quay-lantern-${tier}.glb`,import.meta.url).href;

export function streetLamps(sites: LampSite[], tier: ModelTier) {
  return installedFixture(sites.map(s => ({...s,kind:"quay-lantern"})),file(tier),"quay-lantern",tier === "ultra" ? file("low") : undefined);
}
