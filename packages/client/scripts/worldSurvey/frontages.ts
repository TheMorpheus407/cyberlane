// node packages/client/scripts/worldSurvey/frontages.ts [archived layout filename prefix]
import {readFileSync} from "node:fs";
import {maps} from "./files.ts";
import {KIT_TABLE} from "../../src/game/worldLibrary.ts";
import {planWorld} from "../../src/game/worldPlan.ts";
import {buildingPlaces,type BuildingPlace} from "../../src/game/world/buildings/layout.ts";
import {shopPlan} from "../../src/game/world/shopPlan.ts";
import {frontageSurvey} from "../../src/game/world/buildings/frontageSurvey.ts";

const round = (n: number) => Math.round(n*100)/100;
const result = Object.fromEntries(maps.map(map => {
  const plan = planWorld(map,{kit:KIT_TABLE});
  const prefix = process.argv[2];
  const snapshot: {loops:number[][];places:BuildingPlace[]} = prefix ?
    JSON.parse(readFileSync(prefix+"-"+map.id+".json","utf8")) :
    {loops:plan.loops,places:buildingPlaces(map,plan,KIT_TABLE,shopPlan(map,plan,KIT_TABLE))};
  const {summary,contours} = frontageSurvey(map,snapshot.loops,snapshot.places);
  const streetTypes = Object.fromEntries(Object.entries(summary).map(([tag,row])=>[tag,
    Object.fromEntries(Object.entries(row).map(([key,v])=>[key,round(v)]))]));
  return [map.id,{streetTypes,contours:contours.map(row=>{
    const counts: Record<string,number> = {};
    for (const s of row.samples) counts[s.kind] = (counts[s.kind]??0)+1;
    const length = row.length/row.samples.length;
    return {index:row.index,length:round(row.length),start:row.samples.length ?
      [round(row.samples[0].x),round(row.samples[0].y)] : [],
      metres:Object.fromEntries(Object.entries(counts).map(([k,n])=>[k,round(n*length)]))};
  })}];
}));
console.log(JSON.stringify(result,null,2));
