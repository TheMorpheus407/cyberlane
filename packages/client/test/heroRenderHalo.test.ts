import { describe, it } from "node:test";
import assert from "node:assert/strict";
import { heroRenderConfigFor, resolveHeroPartStyle } from "../src/game/heroRenderConfig.ts";

describe("HALO on the hero shader", () => {
  it("is opted in with a ramp map and keeps the illustration in the shop", () => {
    const halo = heroRenderConfigFor("halo");
    assert.ok(halo);
    assert.equal(halo.maps.ramp, "ramp");
    assert.equal(halo.preferStage3d, false);
  });

  it("styles the one-material figure as delivered and the microphone as metal", () => {
    const halo = heroRenderConfigFor("halo")!;
    const figure = resolveHeroPartStyle(halo, "body", "halo_figure");
    const mic = resolveHeroPartStyle(halo, "mic_pistol", "halo_mic_pistol");
    assert.equal(figure.rampRow, 4);
    assert.ok(mic.metalness > figure.metalness);
    // The collar's piping is his team light.
    assert.ok((figure.emissiveScale ?? 1) > 1);
  });
});
