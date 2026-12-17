// Build-order presets: the check both the server and the client run on untrusted libraries.
import assert from "node:assert/strict";
import { test } from "node:test";
import { checkPresetLibrary, PRESET_FORMAT, PRESET_LIMITS } from "../src/index.ts";

const preset = (over: Record<string, unknown> = {}) => ({ id: "p1", name: "Carry", figure: null, steps: ["stat:weapon:up", "add:needle"], ...over });

test("presets: a well-formed library passes and comes back clean", () => {
  const lib = checkPresetLibrary({ presets: [preset(), preset({ id: "p2", name: "  Lux burst ", figure: "lux", steps: ["prog:needle:root.do[0].onHit[1]:amount.weaponPower:up"] })], chosen: { lux: "p2", sudo: "p1" }, extra: 1 });
  assert.deepEqual(lib, {
    version: 1,
    presets: [
      { id: "p1", name: "Carry", figure: null, steps: ["stat:weapon:up", "add:needle"] },
      { id: "p2", name: "Lux burst", figure: "lux", steps: ["prog:needle:root.do[0].onHit[1]:amount.weaponPower:up"] },
    ],
    chosen: { lux: "p2", sudo: "p1" },
  });
  assert.deepEqual(checkPresetLibrary({ presets: [] }), { version: 1, presets: [], chosen: {} });
});

test("presets: the format number is carried; a library without one is format 1, a newer one is refused", () => {
  assert.equal(checkPresetLibrary({ version: PRESET_FORMAT, presets: [preset({ steps: ["add:needle:needle", "add:needle:needle-2"] })] })?.version, PRESET_FORMAT);
  assert.equal(checkPresetLibrary({ presets: [preset()] })?.version, 1);
  for (const version of [PRESET_FORMAT + 1, 0, 1.5, "2"]) assert.equal(checkPresetLibrary({ version, presets: [] }), null, `format ${String(version)}`);
});

test("presets: a choice that names no preset, or one made for another Operative, is dropped", () => {
  const lib = checkPresetLibrary({ presets: [preset({ figure: "lux" })], chosen: { lux: "p1", sudo: "p1", hush: "gone" } });
  assert.deepEqual(lib?.chosen, { lux: "p1" });
});

test("presets: out of shape or over a limit is refused as a whole", () => {
  const bad: unknown[] = [
    null,
    [],
    { presets: "x" },
    { presets: [preset(), preset()] },
    { presets: [preset({ id: "a b" })] },
    { presets: [preset({ id: "x".repeat(PRESET_LIMITS.idLength + 1) })] },
    { presets: [preset({ name: "   " })] },
    { presets: [preset({ name: "n".repeat(PRESET_LIMITS.nameLength + 1) })] },
    { presets: [preset({ figure: "nobody" })] },
    { presets: [preset({ steps: ["stat:weapon:up", 3] })] },
    { presets: [preset({ steps: ["<script>"] })] },
    { presets: [preset({ steps: ["s".repeat(PRESET_LIMITS.stepLength + 1)] })] },
    { presets: [preset({ steps: Array.from({ length: PRESET_LIMITS.steps + 1 }, () => "stat:weapon:up") })] },
    { presets: Array.from({ length: PRESET_LIMITS.presets + 1 }, (_, i) => preset({ id: `p${i}` })) },
    { presets: [preset()], chosen: { nobody: "p1" } },
    { presets: [preset()], chosen: [] },
  ];
  for (const raw of bad) assert.equal(checkPresetLibrary(raw), null, JSON.stringify(raw).slice(0, 80));
});
