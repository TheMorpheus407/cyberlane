import assert from "node:assert/strict";
import { test } from "node:test";
import { readFileSync } from "node:fs";
import type { MapData } from "@cyberlane/protocol";
import { cityLevels, lowerCityPlaces } from "../src/game/world/buildings/lowerCity.ts";
import { foundationSites, quaySites } from "../src/game/world/buildings/bankPlan.ts";
import { sceneryGrid, occupiedCells } from "../src/game/world/solidFootprints.ts";

test("the podium follows the bank building footprint and supports it down to street level", () => {
  const building = {x: 0,y: 60,yaw: .5,bottom: cityLevels.deck,width: 5,depth: 4,height: 6,kind: "credence" as const};
  const courses = foundationSites([building,{...building,x: 10}],240,150);
  assert.equal(courses.length,3);
  let top: number = cityLevels.street;
  for (const p of courses) {
    assert.deepEqual([p.x,p.y,p.yaw,p.width,p.depth],[building.x,building.y,building.yaw,building.width,building.depth]);
    assert.ok(p.bottom<=top && p.bottom+p.height>top);
    top=p.bottom+p.height;
  }
  assert.ok(Math.abs(top-building.bottom)<.00001);
});

for (const id of ["district","backstreet"]) {
  const map: MapData = JSON.parse(readFileSync(new URL(`../../../content/maps/${id}.json`,import.meta.url),"utf8"));
  test(id+" exterior galleries turn the corners and stay on their own pavement", () => {
    let upper = 0, lower = 0;
    for (const site of lowerCityPlaces(map)) {
      assert.notEqual(site.kind,"corner-house");
      const dx = (Math.abs(Math.cos(site.yaw))*site.width+Math.abs(Math.sin(site.yaw))*site.depth)/2;
      const dz = (Math.abs(Math.sin(site.yaw))*site.width+Math.abs(Math.cos(site.yaw))*site.depth)/2;
      const corners = [-dx,dx].flatMap(x => [-dz,dz].map(z =>
        Math.max(-site.x-x,site.x+x-map.width,-site.y-z,site.y+z-map.height)));
      if (site.bottom === cityLevels.gallery) {
        upper++;
        assert.ok(corners.every(d => d>0 && d<=cityLevels.galleryDepth));
      } else {
        lower++;
        assert.equal(site.bottom,cityLevels.street);
        assert.ok(corners.every(d => d>cityLevels.galleryDepth));
      }
    }
    assert.ok(upper>40 && lower>40);
  });

  test(id+" generated retaining bays support both pavements continuously beyond playable cells", () => {
    type Span = [number,number];
    const grid = sceneryGrid(map);
    const sites = quaySites(map.width,map.height);
    for (const [offset,top,bottom] of [[0,cityLevels.deck,cityLevels.gallery],
      [cityLevels.galleryDepth,cityLevels.gallery,cityLevels.street]]) {
      const spans: Span[][] = [[],[],[],[]];
      for (const p of sites) {
        if (Math.abs(p.bottom+p.height-top) > .001) continue;
        assert.ok(p.bottom <= bottom);
        assert.deepEqual(occupiedCells(grid,p),[]);
        const side = [-Math.PI/2,Math.PI/2,Math.PI,0].indexOf(p.yaw);
        assert.ok(side>=0);
        const along = side<2 ? p.y : p.x;
        spans[side].push([along-p.width/2,along+p.width/2]);
      }
      for (const [side,segments] of spans.entries()) {
        let end = -offset;
        for (const [first,last] of segments.sort((a,b) => a[0]-b[0])) {
          assert.ok(first<=end+.0001);
          end=Math.max(end,last);
        }
        assert.ok(end>=(side<2 ? map.height : map.width)+offset-.0001);
      }
    }
  });
}
