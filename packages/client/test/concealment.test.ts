// The own figure's concealment as the client shows it (a player is shown that the own figure is
// invisible in the grass): the display model, the interface line, and the figure look's material patch.
import assert from "node:assert/strict";
import { test } from "node:test";
import * as THREE from "three";
import { approach, ConcealDisplay, concealStatus } from "../src/game/concealModel.ts";
import { ConcealLook } from "../src/game/concealLook.ts";

test("concealment display: an own act shows the figure at once for exactly the reveal time, then the core's flag again", () => {
  const d = new ConcealDisplay();
  assert.equal(d.hidden(true, 100), true, "the core says hidden, nothing acted");
  assert.equal(d.hidden(false, 100), false, "the core says seen");
  d.acted(100, 60);
  assert.equal(d.hidden(true, 100), false, "the frame of the shot: shown as seen, before any view says so");
  assert.equal(d.hidden(true, 160), false, "the last tick of the reveal");
  assert.equal(d.hidden(true, 160.5), true, "after it the core's flag holds again");
  d.acted(200, 60, 15);
  assert.equal(d.hidden(true, 274), false, "a cast adds its wind-up");
  assert.equal(d.hidden(true, 275.5), true);
  d.acted(300, 60);
  d.reset();
  assert.equal(d.hidden(true, 301), true, "death or a new life forgets the last act");
});

test("concealment display: the line under the own meters and the fade", () => {
  assert.equal(concealStatus(true, true, true), "Hidden");
  assert.equal(concealStatus(true, true, false), "Hidden", "stealth away from cover");
  assert.equal(concealStatus(true, false, true), "Revealed", "in cover, but seen or just acted");
  assert.equal(concealStatus(true, false, false), "");
  assert.equal(concealStatus(false, true, true), "", "offline says nothing about cover");
  assert.equal(approach(0, 1, 1 / 60), 8 / 60);
  assert.equal(approach(0.95, 1, 0.1), 1, "never past the target");
  assert.equal(approach(1, 0, 0.5), 0);
  assert.equal(approach(0.5, 0.5, 0.1), 0.5);
});

/** A stand-in for a figure: one body part with the figure shader's names, one ink outline, one other material. */
function figure(): { root: THREE.Group; body: THREE.ShaderMaterial; outline: THREE.ShaderMaterial; glass: THREE.ShaderMaterial; other: THREE.MeshBasicMaterial } {
  const body = new THREE.ShaderMaterial({
    uniforms: { teamColor: { value: new THREE.Color(1, 0, 0) } },
    fragmentShader: "varying vec3 vLocalPos;\nvoid main() {\n  vec3 nSurf = vec3(0.0, 0.0, 1.0);\n  vec3 viewDir = vec3(0.0, 0.0, 1.0);\n  gl_FragColor = vec4(1.0);\n  #include <colorspace_fragment>\n}",
  });
  const glass = new THREE.ShaderMaterial({
    uniforms: { teamColor: { value: new THREE.Color(1, 0, 0) } },
    transparent: true,
    fragmentShader: "void main() {\n  gl_FragColor = vec4(0.5);\n  #include <colorspace_fragment>\n}",
  });
  const outline = new THREE.ShaderMaterial({
    uniforms: { inkColor: { value: new THREE.Color(0, 0, 0) }, dim: { value: 1 } },
    side: THREE.BackSide,
    fragmentShader: "uniform vec3 inkColor;\nuniform float dim;\nvoid main() {\n  vec3 col = inkColor;\n  gl_FragColor = vec4(col * dim, 1.0);\n  #include <colorspace_fragment>\n}",
  });
  const other = new THREE.MeshBasicMaterial();
  const root = new THREE.Group();
  const geo = new THREE.BoxGeometry();
  root.add(new THREE.Mesh(geo, body), new THREE.Mesh(geo, glass), new THREE.Mesh(geo, outline), new THREE.Mesh(geo, other));
  return { root, body, outline, glass, other };
}

test("concealment look: the figure's own materials are patched once; blending is on only while it shows", () => {
  const f = figure();
  const look = new ConcealLook(f.root);
  assert.ok(f.body.fragmentShader.includes("concealAmount") && f.body.fragmentShader.includes("nSurf, viewDir"), "the body gets the rim-lit ghost");
  assert.ok(f.glass.fragmentShader.includes("concealAmount") && !f.glass.fragmentShader.includes("dot(nSurf"), "a part without surface normals gets the plain variant");
  assert.ok(f.outline.fragmentShader.includes("mix(col * dim, concealTint"), "the ink outline turns into a tinted line");
  assert.equal(f.other.transparent, false);
  assert.equal(f.body.transparent, false, "drawn opaque until it shows concealment");
  look.set(0.5);
  assert.deepEqual([f.body.transparent, f.outline.transparent, f.glass.transparent], [true, true, true]);
  assert.equal(f.body.uniforms.concealAmount.value, 0.5);
  look.set(0);
  assert.deepEqual([f.body.transparent, f.outline.transparent, f.glass.transparent], [false, false, true], "a part that blends by itself keeps blending");
  const again = new ConcealLook(f.root);
  again.set(1);
  assert.equal(f.body.uniforms.concealAmount.value, 0, "a second patch leaves the first one's materials alone");
  assert.equal(f.body.fragmentShader.split("uniform float concealAmount").length, 2, "the uniform is declared once");
});
