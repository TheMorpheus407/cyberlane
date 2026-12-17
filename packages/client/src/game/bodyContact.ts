import { contactBeat } from "./contactBeat.ts";
import * as THREE from "three";
import type { HitScale } from "./hitFeedbackModel.ts";

export class BodyContact {
  readonly light = { value: 0 };
  readonly color = { value: new THREE.Color() };
  dx = 0;
  dy = 0;
  private start = -Infinity;
  private hit: HitScale | null = null;
  private ux = 0;
  private uy = 0;

  attach(body: THREE.Object3D, shared = false): void {
    body.traverse(mesh => {
      if (!(mesh instanceof THREE.Mesh)) return;
      for (const mat of Array.isArray(mesh.material) ? mesh.material : [mesh.material]) {
        if (!(mat instanceof THREE.ShaderMaterial) || !mat.uniforms.ledMap) continue;
        if (!mat.uniforms.contactLight) {
          const normal = mat.uniforms.stageMode
            ? "vSurfNormalW"
            : mat.fragmentShader.includes("vNormalW")
              ? "vNormalW"
              : mat.fragmentShader.includes("varying vec3 n;")
                ? "n"
                : null;
          if (!normal) continue;
          mat.uniforms.contactLight = shared ? { value: 0 } : this.light;
          mat.uniforms.contactColor = shared ? { value: new THREE.Color() } : this.color;
          const rim = `1.0 - smoothstep(0.08, 0.35, abs((viewMatrix * vec4(normalize(${normal}), 0.0)).z))`;
          mat.fragmentShader = "uniform float contactLight; uniform vec3 contactColor;\n" + mat.fragmentShader.replace("#include <colorspace_fragment>",
            `gl_FragColor.rgb = mix(gl_FragColor.rgb, contactColor, contactLight * (${rim}));\n#include <colorspace_fragment>`);
          mat.needsUpdate = true;
        }
        // Cached opening poses share materials between instances.
        if (shared) mesh.onBeforeRender = () => {
          mat.uniforms.contactLight.value = this.light.value;
          mat.uniforms.contactColor.value.copy(this.color.value);
          mat.uniformsNeedUpdate = true;
        };
      }
    });
  }

  strike(now: number, hit: HitScale, dx: number, dy: number, color = 0xffffff): void {
    if (this.hit && now - this.start < 0.08 && hit.flash <= this.hit.flash) return;
    this.color.value.setHex(color);
    this.start = now;
    this.hit = hit;
    this.ux = dx;
    this.uy = dy;
  }

  private sampledContact = -Infinity;
  holdPose(now: number): boolean {
    if (!this.hit?.hold || now - this.start >= this.hit.hold) return false;
    const held = this.sampledContact === this.start;
    this.sampledContact = this.start;
    return held;
  }

  update(now: number): void {
    if (!this.hit) return;
    const age = Math.max(0, now - this.start - this.hit.hold);
    const beat = contactBeat(age, this.hit.heavy);
    this.light.value = this.hit.flash * beat.light;
    const kick = this.hit.displacement * Math.max(0, 1 - age / this.hit.life) ** 2;
    this.dx = this.ux * kick;
    this.dy = this.uy * kick;
    if (age >= this.hit.life) this.hit = null;
  }
}
