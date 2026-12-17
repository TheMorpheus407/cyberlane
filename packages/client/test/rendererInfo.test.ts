import assert from "node:assert/strict";
import { test } from "node:test";
import { worldQuality } from "../src/game/render/quality.ts";
import { FrameMeter, classifyRenderer, frameText, graphicsStatus, rendererLabel, softwareNotice } from "../src/game/render/rendererInfo.ts";

const NVIDIA = "ANGLE (NVIDIA, NVIDIA GeForce RTX 5090 (0x00002B85) Direct3D11 vs_5_0 ps_5_0, D3D11)";
const SWIFT = "ANGLE (Google, Vulkan 1.3.0 (SwiftShader Device (Subzero) (0x0000C0DE)), SwiftShader driver)";
const LLVMPIPE = "llvmpipe (LLVM 17.0.6, 256 bits)";

const TABLE: [string, string, boolean, string][] = [
  [NVIDIA, "dedicated", true, "high"],
  ["ANGLE (NVIDIA Corporation, NVIDIA GeForce GTX 1060/PCIe/SSE2, OpenGL 4.5.0)", "dedicated", true, "high"],
  ["ANGLE (AMD, AMD Radeon RX 6700 XT (0x000073DF) Direct3D11 vs_5_0 ps_5_0, D3D11)", "dedicated", true, "high"],
  ["ANGLE (Intel, Intel(R) Arc(TM) A770 Graphics (0x000056A0) Direct3D11 vs_5_0 ps_5_0, D3D11)", "dedicated", true, "high"],
  ["ANGLE (Intel, Intel(R) UHD Graphics 620 (0x00005917) Direct3D11 vs_5_0 ps_5_0, D3D11)", "integrated", true, "medium"],
  ["Mesa Intel(R) Iris(R) Xe Graphics (TGL GT2)", "integrated", true, "medium"],
  ["ANGLE (AMD, AMD Radeon(TM) Graphics (0x00001638) Direct3D11 vs_5_0 ps_5_0, D3D11)", "integrated", true, "medium"],
  ["ANGLE (Apple, ANGLE Metal Renderer: Apple M2 Pro, Unspecified Version)", "hardware", true, "high"],
  ["Apple GPU", "hardware", true, "high"],
  ["Mali-G78", "mobile", true, "medium"],
  ["Adreno (TM) 740", "mobile", true, "medium"],
  [SWIFT, "software", false, "low"],
  ["Google SwiftShader", "software", false, "low"],
  [LLVMPIPE, "software", false, "low"],
  ["softpipe", "software", false, "low"],
  ["ANGLE (Microsoft, Microsoft Basic Render Driver (0x0000008C) Direct3D11 vs_5_0 ps_5_0, D3D11)", "software", false, "low"],
  ["Generic Software Renderer", "software", false, "low"],
  ["", "none", false, "low"],
];

test("renderer: the class and the starting tier a renderer string gives", () => {
  for (const [name, kind, hardware, tier] of TABLE) {
    const c = classifyRenderer(name);
    assert.deepEqual([c.kind, c.hardware, c.tier], [kind, hardware, tier], name || "(empty)");
    assert.equal(worldQuality("auto", name), tier, name || "(empty)");
  }
});

test("renderer: a quality the player set is never changed by the renderer", () => {
  assert.equal(worldQuality("high", SWIFT), "high");
  assert.equal(worldQuality("low", NVIDIA), "low");
  assert.equal(worldQuality("medium", ""), "medium");
});

test("renderer: the name shown is the chip, without the browser's wrapper", () => {
  assert.equal(rendererLabel(NVIDIA), "NVIDIA GeForce RTX 5090");
  assert.equal(rendererLabel("ANGLE (Apple, ANGLE Metal Renderer: Apple M2 Pro, Unspecified Version)"), "Apple M2 Pro");
  assert.equal(rendererLabel(LLVMPIPE), LLVMPIPE);
  assert.equal(rendererLabel("ANGLE (NVIDIA, Vulkan 1.4.357 (NVIDIA NVIDIA GeForce RTX 5090 (0x00002B85)), NVIDIA-590.44.1)"), "NVIDIA GeForce RTX 5090");
  assert.equal(rendererLabel(SWIFT), "SwiftShader Device (Subzero)");
});

test("renderer: the settings lines in the menu and in a match", () => {
  const menu = graphicsStatus(NVIDIA, "auto", null, null);
  assert.deepEqual(menu, { renderer: "NVIDIA GeForce RTX 5090", drawnBy: "GPU (graphics card)", hardware: true, quality: "High (chosen automatically for this renderer)", frame: null });
  const soft = graphicsStatus(LLVMPIPE, "auto", "low", { average: 40, p95: 55.25 });
  assert.equal(soft.drawnBy, "Software renderer: drawn on the CPU");
  assert.equal(soft.hardware, false);
  assert.equal(soft.quality, "Low (chosen automatically for this renderer)");
  assert.equal(soft.frame, "40.0 ms (25 FPS), 95 % under 55.3 ms");
  assert.equal(graphicsStatus(NVIDIA, "medium", "medium", null).quality, "Medium (set by you)");
  assert.equal(graphicsStatus(NVIDIA, "low", "high", null).quality, "High (set to Low for the next match)");
  assert.equal(graphicsStatus("", "auto", null, null).renderer, "none");
  assert.equal(frameText({ average: 0, p95: 0 }), null);
});

test("renderer: the notice shows once per software renderer and never for a graphics chip", () => {
  assert.equal(softwareNotice(NVIDIA, null), null);
  const first = softwareNotice(SWIFT, null);
  assert.ok(first && /drawn on the CPU/.test(first.title) && first.steps.length === 3);
  assert.ok(first.steps.some((s) => s.includes("hardware acceleration")) && first.steps.some((s) => s.includes("chrome://gpu")));
  assert.equal(softwareNotice(SWIFT, first.key), null, "dismissed for this renderer");
  assert.ok(softwareNotice(LLVMPIPE, first.key), "another software renderer shows it again");
  assert.match(softwareNotice("", null)?.title ?? "", /no WebGL/);
});

test("frame meter: average and 95th percentile of the last frames; pauses do not count", () => {
  const m = new FrameMeter(100);
  assert.equal(m.figure(), null);
  let t = 0;
  for (let i = 0; i < 100; i++) m.tick((t += i < 95 ? 10 : 30));
  m.tick(t + 5000);
  const f = m.figure();
  assert.ok(f);
  assert.ok(Math.abs(f.average - (94 * 10 + 5 * 30) / 99) < 0.01, String(f.average));
  assert.equal(f.p95, 30);
});
