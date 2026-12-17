import { describe, it } from "node:test";
import assert from "node:assert/strict";
import { loadContent } from "@cyberlane/league";
import type { PlayerView } from "@cyberlane/protocol";
import { FogField } from "../src/game/fog.ts";
import { Nav } from "../src/game/nav.ts";

describe("FogField revision tracking", () => {
  it("increments version only when ease() changes visibility bytes", () => {
    const content = loadContent("backstreet", "1v1");
    const nav = new Nav(content.map, content.balance, "A");
    const fog = new FogField(nav, content.map.width, content.map.height);
    assert.equal(fog.version, 0);

    const spawnA = content.map.bases[0].spawns[0];
    const spawnB = content.map.bases[1].spawns[0];
    const view = {
      entities: [{ x: spawnA.x, y: spawnA.y, vision: 12, kind: "operative", detects: false }],
      structures: [],
      team: "A",
      objectives: [],
    } as unknown as PlayerView;

    fog.compute(view);
    fog.ease(1, true);
    const settledVersion = fog.version;
    assert.ok(settledVersion > 0);

    // Further ease() steps with no target change leave version untouched so minimap skips re-rasterizing fog.
    fog.ease(0.016, false);
    fog.ease(0.016, false);
    assert.equal(fog.version, settledVersion);

    // Moving the vision source bumps version again.
    view.entities[0].x = spawnB.x;
    view.entities[0].y = spawnB.y;
    fog.compute(view);
    fog.ease(1, true);
    assert.ok(fog.version > settledVersion);
  });
});
