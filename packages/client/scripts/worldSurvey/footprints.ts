// node packages/client/scripts/worldSurvey/footprints.ts
import type { MapData } from "@cyberlane/sim";
import district from "../../../../content/maps/district.json" with { type: "json" };
import backstreet from "../../../../content/maps/backstreet.json" with { type: "json" };
import table from "../../../../art/world/world_table.json" with { type: "json" };
import { planWorld, type KitDims } from "../../src/game/worldPlan.ts";
import { buildingPlaces } from "../../src/game/world/buildings/layout.ts";
import { lowerCityPlaces } from "../../src/game/world/buildings/lowerCity.ts";
import { shopPlan } from "../../src/game/world/shopPlan.ts";
import { sceneryGrid } from "../../src/game/world/solidFootprints.ts";
import { surveySolids } from "../../src/game/world/solidSurvey.ts";

const kit = Object.fromEntries(Object.entries(table).filter(([k]) => k !== "_doc")) as unknown as Record<string,KitDims>;
const report = [district,backstreet].map(raw => {
  const map = raw as unknown as MapData;
  const plan = planWorld(map,{ kit });
  const places = buildingPlaces(map,plan,kit,shopPlan(map,plan,kit));
  return { map: map.id, ...surveySolids(sceneryGrid(map),plan,kit,places,lowerCityPlaces(map,places)) };
});
console.log(JSON.stringify(report,null,2));
if (report.some(r => r.crossings.length)) process.exitCode = 1;
