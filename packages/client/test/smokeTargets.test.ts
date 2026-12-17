import assert from "node:assert/strict";
import { test } from "node:test";
import { coverAt, getEntity, lineClear, refreshDerived, sourceSees } from "@cyberlane/sim";
import { aliasFor, loadMap, operative, place, scene, view } from "../../sim/test/helpers.ts";
import { Stage } from "../scripts/smokeObjectives.ts";
import { stageQueueTarget } from "../scripts/smokeTargets.ts";

test("queued cast stages a visible, walkable approach from beside a District wall", async () => {
  const m = scene({ map: loadMap("district"), teamSize: 4 });
  const me = operative(m, 0);
  place(m, me, 14, 58);
  assert.equal(lineClear(m.ctx.grid, m.ctx.grid.open, me.x, me.y, me.x + 12, me.y - 4), false);

  const stage = new Stage();
  const queued = stageQueueTarget(stage, 0);
  stage.hook(null, m);
  const target = await queued;
  assert.ok(target);
  assert.equal(target.distance, 10);
  const drone = getEntity(m.world, target.id)!;
  const grid = m.ctx.grid;
  assert.ok(lineClear(grid, grid.nav, me.x, me.y, drone.x, drone.y));
  assert.ok(sourceSees(grid, me.x, me.y, me.vision, coverAt(grid, me.x, me.y), drone.x, drone.y, coverAt(grid, drone.x, drone.y)));
  refreshDerived(m.ctx, m.world);
  const id = aliasFor(m, 0, drone);
  assert.ok(id > 0);
  assert.ok(view(m, 0).entities.some(entity => entity.id === id));
});
