import assert from "node:assert/strict";
import { test } from "node:test";
import type { MapData } from "@cyberlane/protocol";
import district from "../../../content/maps/district.json" with { type: "json" };
import kitTable from "../../../art/world/world_table.json" with { type: "json" };
import { FLOOR_KINDS, fieldBytes, fieldFromBytes, floorMaterialAt, planWorld, sampleField } from "../src/game/worldPlan.ts";
import type { Field, FloorKind, KitDims } from "../src/game/worldPlan.ts";

test("every two-centimetre sample of the walkable pit lip has a matching drawn paving tile", () => {
  const map=district as MapData;
  const kit=Object.fromEntries(Object.entries(kitTable).filter(([key]) => key!=="_doc")) as unknown as Record<string,KitDims>;
  const plan=planWorld(map,{kit});
  const quantise=(f: Field) => fieldFromBytes(fieldBytes(f),f);
  const walk=quantise(plan.walk);
  const kinds=Object.fromEntries(FLOOR_KINDS.map(kind => [kind,quantise(plan.kinds[kind])])) as Record<FloorKind,Field>;
  const tileKey=(x: number,y: number,kind: FloorKind) => [Math.floor(x/4),Math.floor(y/4),kind].join("/");
  const drawn=new Set(plan.placements.flatMap(p => p.layer==="floor" && p.floor ? [tileKey(p.x,p.y,p.floor)] : []));
  for (const pit of map.walkable) {
    if (pit.tag!=="pit" || pit.shape!=="disc") continue;
    const spacing=.02, limit=Math.ceil((pit.r+.6)/spacing);
    let inSeam=0;
    for (let i=-limit;i<=limit;i++) for (let j=-limit;j<=limit;j++) {
      const u=i*spacing, v=j*spacing;
      if (Math.abs(Math.hypot(u,v)-pit.r)>.6) continue;
      const x: number=pit.x+u, y: number=pit.y+v;
      const d=sampleField(walk,x,y);
      if (d>=0) continue;
      if (FLOOR_KINDS.every(k => sampleField(kinds[k],x,y)>=0)) inSeam++;
      const owner=floorMaterialAt(d,kinds,x,y);
      assert.ok(owner && drawn.has(tileKey(x,y,owner)),`missing paving at ${x},${y}`);
    }
    assert.ok(inSeam>0,"exercise the junction between independently filtered stock masks");
  }
});
