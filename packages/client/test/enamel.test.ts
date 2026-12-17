import assert from "node:assert/strict";
import { test } from "node:test";
import { maps } from "../scripts/worldSurvey/files.ts";
import { KIT_TABLE } from "../src/game/worldLibrary.ts";
import { planWorld } from "../src/game/worldPlan.ts";
import { enamelPlan,supportedPrint } from "../src/game/world/enamelPlan.ts";
import { streetPlan } from "../src/game/world/streetPlan.ts";
import { exchangeGuides } from "../src/game/world/exchangeGuides.ts";

for (const map of maps) test(map.name+" keeps the exchange engraving and its lights clear of every landing",()=>{
  const {placements,walk} = planWorld(map,{kit:KIT_TABLE});
  const streets = streetPlan(map,placements);
  const {marks,labels} = enamelPlan(streets,walk);
  const signs = marks.filter(m=>m.motif==="exchange");
  assert.equal(signs.length,map.bases.length);
  for (const base of map.bases) {
    const sign = signs.find(s=>Math.hypot(s.x-base.x,s.y-base.y)<base.r);
    assert.ok(sign);
    for (const p of base.spawns) {
      assert.ok(Math.hypot(Math.max(0,Math.abs(p.x-sign.x)-sign.width/2),
        Math.max(0,Math.abs(p.y-sign.y)-sign.depth/2))>1.54);
      for (const lamp of exchangeGuides(placements)) assert.ok(Math.hypot(lamp.x-p.x,lamp.y-p.y)>1.75);
    }
  }
  assert.ok(labels.length>20);
  for (const label of labels) {
    assert.ok(Math.cos(label.angle)>=.49,label.text);
    assert.ok(supportedPrint(label,walk),label.text);
  }
});
