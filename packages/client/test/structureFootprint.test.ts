import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { test } from "node:test";
import balance from "../../../content/balance.json" with { type: "json" };
import rigs from "../../../art/models/structures_table.json" with { type: "json" };
import units from "../../../art/models/units_table.json" with { type: "json" };
import { fitStructureFootprint } from "../src/game/world/structureFootprint.ts";

interface GeometryFile {
  meshes: { primitives: { attributes: { POSITION: number } }[] }[];
  accessors: { bufferView: number; componentType: number; type: string; count: number; byteOffset?: number }[];
  bufferViews: { byteOffset?: number; byteStride?: number }[];
}

function outerRadius(name: string): number {
  const rel = name === "relay" ? `../../../art/models/field/units/${name}.glb` : `../../../art/world/gen/holdfast/${name}.glb`;
  const buf = readFileSync(new URL(rel, import.meta.url));
  const jsonEnd = 20 + buf.readUInt32LE(12);
  const gltf: GeometryFile = JSON.parse(buf.toString("utf8", 20, jsonEnd));
  let radius = 0;
  for (const mesh of gltf.meshes) {
    for (const primitive of mesh.primitives) {
      const a = gltf.accessors[primitive.attributes.POSITION];
      assert.equal(a.componentType, 5126);
      assert.equal(a.type, "VEC3");
      const view = gltf.bufferViews[a.bufferView];
      const start = jsonEnd + 8 + (view.byteOffset ?? 0) + (a.byteOffset ?? 0);
      for (let i = 0; i < a.count; i++) {
        const offset = start + i * (view.byteStride ?? 12);
        radius = Math.max(radius, Math.hypot(buf.readFloatLE(offset), buf.readFloatLE(offset + 8)));
      }
    }
  }
  assert.ok(radius > 0);
  return radius;
}

test("all irregular structure hulls fit the live collision radius at every heading", () => {
  const structures = balance.structures;
  for (const [name, authored, collision] of [
    ["node", rigs.node.radius, structures.outer.radius],
    ["node", rigs.node.radius, structures.middle.radius],
    ["gate", rigs.gate.radius, structures.gate.radius],
    ["core", rigs.core.radius, structures.core.radius],
    ["relay", units.relay.radius, balance.objectives.relay.radius],
  ] as const) {
    const actual = outerRadius(name);
    const fitted = actual * fitStructureFootprint(authored, collision);
    assert.ok(fitted <= collision, `${name} reaches ${fitted} m outside its ${collision} m footprint`);
    if (actual < collision) assert.equal(fitted, actual);
  }
});
