import assert from "node:assert/strict";
import test from "node:test";
import { buildGrid, coverAt, type MapData } from "@cyberlane/sim";
import district from "../../../content/maps/district.json" with { type: "json" };
import backstreet from "../../../content/maps/backstreet.json" with { type: "json" };
import { brushBeds, brushCell, soilEdges, specimen } from "../src/game/world/plates/brushPlan.ts";
import {exposeLeaves} from "../src/game/world/plates/canopyExposure.ts";

test("revealing or hiding a brush patch eases its pigment even after a dropped frame",() => {
  const pixels=Uint8Array.of(0,17), target=Uint8Array.of(255,255), cells=Uint32Array.of(0);
  exposeLeaves(pixels,target,cells,380);
  assert.ok(pixels[0]>0 && pixels[0]<70);
  assert.equal(pixels[1],17);
  for (let i=0;i<100;i++) exposeLeaves(pixels,target,cells,33);
  assert.equal(pixels[0],255);
  target[0]=0;
  exposeLeaves(pixels,target,cells,380);
  assert.ok(pixels[0]>185 && pixels[0]<255);
});

test("mulch meets paving at the outer boundaries and exposes holes inside a bed",() => {
  const cover=Int16Array.of(-1,-1,-1,-1, 3,3,3,-1, 3,-1,3,3, 3,3,3,3);
  const edges=soilEdges({cell:1,cols:4,rows:4,cover});
  assert.equal(edges[5],1|8|16);
  assert.equal(edges[0],0);
  assert.equal(edges[8],1|2|4);
  assert.equal(edges[15],1|4|16);
});

for (const raw of [district,backstreet]) {
  const map=raw as unknown as MapData;
  test(map.name+" planting includes each stealth cell at every detail level",() => {
    const grid=buildGrid(map,[]);
    for (const tier of ["low","medium","high"] as const) {
      const beds=brushBeds(map,grid,tier);
      assert.equal(new Set(beds.flatMap(b=>b.crowns.map(specimen))).size,6,"two independent meshes for each species");
      const bedById=new Map(beds.map(b => [b.id,b]));
      for(let i=0;i<grid.cover.length;i++) {
        const id=grid.cover[i];
        if (id<0) continue;
        const x=(i%grid.cols+.5)*grid.cell,z=(Math.floor(i/grid.cols)+.5)*grid.cell;
        const bed=bedById.get(id);
        assert.ok(bed && x>=bed.left && x<=bed.right && z>=bed.top && z<=bed.bottom);
        assert.equal(brushCell(grid,x,z),coverAt(grid,x,z));
      }
      for(const bed of beds) {
        if (bed.crowns.length>15) assert.ok(new Set(bed.crowns.map(c => c.species)).size>=2);
        for(const c of bed.crowns) {
          assert.equal(coverAt(grid,c.x,c.z),bed.id);
          const cell=Math.floor(c.z/grid.cell)*grid.cols+Math.floor(c.x/grid.cell);
          if (!grid.nav[cell]) assert.ok(c.height<=.12 && c.radius<=.19,"low plants at the wall foot");
          for (let angle=0;angle<2*Math.PI;angle+=Math.PI/8) {
            assert.equal(coverAt(grid,c.x+Math.cos(angle)*c.radius,c.z+Math.sin(angle)*c.radius),bed.id);
          }
        }
      }
    }
  });
}
