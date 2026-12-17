import assert from "node:assert/strict";
import test from "node:test";
import actors from "../../../art/vfx/gen/opening/actor.json" with { type: "json" };
import kit from "../../../art/vfx/gen/opening/kit.json" with { type: "json" };
import roster from "../../../art/models/operatives/operatives_table.json" with { type: "json" };
import { unpackMesh, unpackPalette, type OpeningData } from "../src/game/vfxOpeningData.ts";

test("the first frame has a distinct idle pose for every selectable body and the protected Core", () => {
  assert.deepEqual(Object.keys(actors.models).sort(), [...Object.keys(roster.figures), "core"].sort());
  assert.deepEqual(Object.keys(kit.models).sort(),
    ["ground_alley_4m","ground_base_4m","ground_lane_4m","ground_trench_4m","roof_4m"]);
});

test("every opening mesh addresses its own palette and valid painted triangles", () => {
  for (const data of [actors, kit] as OpeningData[]) {
    for (const [name, parts] of Object.entries(data.models)) {
      assert.ok(parts.length > 0, name);
      for (const part of parts) {
        const image = data.textures[part.base];
        assert.ok(image, name);
        if (part.led) assert.ok(data.textures[part.led], name);
        const mesh = unpackMesh(part, data.cornerUv ? image : undefined);
        const vertices = mesh.position.length / 3;
        assert.ok(vertices >= 3 && mesh.index.length >= 3, name);
        assert.equal(mesh.normal.length, vertices * 3, name);
        assert.ok(mesh.index.every(index => index < vertices), name);
        assert.equal(mesh.uv.length, 2 * (data.cornerUv ? mesh.index.length : vertices), name);
        assert.ok(mesh.uv.every(value => value >= 0 && value <= 1), name);
      }
    }
    for (const image of Object.values(data.textures)) {
      const rgba = unpackPalette(image);
      assert.equal(rgba.length, image.width * image.height * 4);
      assert.ok(rgba.every((value, i) => i % 4 !== 3 || value === 255));
    }
  }
});
