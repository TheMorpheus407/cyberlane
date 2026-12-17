import { GUIDE_BOX, type exchangeGuides } from "./exchangeGuides.ts";
import { installedFixture } from "./installedFixture.ts";

export function exchangeLights(points: ReturnType<typeof exchangeGuides>) {
  const sites = points.map(p=>({...p,...GUIDE_BOX,kind:"inset-beacon"}));
  return installedFixture(sites,new URL("../../../../../art/world/gen/fixtures/inset-beacon.glb",import.meta.url).href,"inset-beacon");
}
