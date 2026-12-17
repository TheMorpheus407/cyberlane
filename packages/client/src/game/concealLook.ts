import * as THREE from "three";
import { CONCEAL_TINT } from "./colors.ts";

/** Seconds of the shimmer, shared by every concealed figure; the unit layer sets it once a frame. */
export const concealClock = { value: 0 };
const TINT = { value: new THREE.Color(CONCEAL_TINT) };

const BODY_INK = "#include <colorspace_fragment>";
const OUTLINE_INK = "gl_FragColor = vec4(col * dim, 1.0);";

/** The look: a half transparent body whose silhouette rim glows in the concealment tint, with a slow rising shimmer. */
function bodyPatch(withSurface: boolean): string {
  const fresnel = withSurface ? "pow(max(1.0 - max(dot(nSurf, viewDir), 0.0), 1e-4), 2.0)" : "0.35";
  const along = withSurface ? "vLocalPos.y * 7.0" : "gl_FragCoord.y * 0.03";
  return /* glsl */ `
  if (concealAmount > 0.0) {
    float _cF = ${fresnel};
    float _cS = 0.5 + 0.5 * sin(${along} - concealClock * 2.6);
    vec3 _cCol = mix(gl_FragColor.rgb, concealTint, concealAmount * (0.18 + 0.5 * _cF));
    _cCol += concealTint * concealAmount * _cF * (0.25 + 0.2 * _cS);
    gl_FragColor = vec4(_cCol, mix(1.0, clamp(0.38 + 0.42 * _cF + 0.08 * _cS, 0.0, 1.0), concealAmount));
  }
  ${BODY_INK}`;
}

/**
 * A figure's look while it is hidden from the enemy (spec v3 section 7, concealment), on the figure's own
 * per-instance materials in the manner of hologram.ts: body materials blend towards a half transparent tinted
 * ghost, the ink outline turns into a tinted line. `set(0)` draws the figure exactly as before, opaque.
 */
export class ConcealLook {
  readonly root: THREE.Object3D;
  private readonly amount = { value: 0 };
  /** Patched materials with the blending they had: a material that blends by itself keeps blending. */
  private readonly mats: { mat: THREE.ShaderMaterial; blends: boolean }[] = [];

  constructor(root: THREE.Object3D) {
    this.root = root;
    root.traverse((obj) => {
      const mesh = obj as THREE.Mesh;
      if (!mesh.isMesh) return;
      for (const mat of Array.isArray(mesh.material) ? mesh.material : [mesh.material]) {
        if (!(mat instanceof THREE.ShaderMaterial) || mat.uniforms.concealAmount || mat.uniforms.holoClock) continue;
        const fs = mat.fragmentShader;
        if (mat.uniforms.teamColor && fs.includes(BODY_INK)) {
          const withSurface = /vec3 nSurf\b/.test(fs) && /vec3 viewDir\b/.test(fs) && fs.includes("vLocalPos");
          mat.fragmentShader = "uniform float concealAmount;\nuniform float concealClock;\nuniform vec3 concealTint;\n" + fs.replace(BODY_INK, bodyPatch(withSurface));
        } else if (mat.side === THREE.BackSide && mat.uniforms.inkColor && fs.includes(OUTLINE_INK)) {
          mat.fragmentShader = "uniform float concealAmount;\nuniform vec3 concealTint;\n" + fs.replace(
            OUTLINE_INK,
            "gl_FragColor = vec4(mix(col * dim, concealTint * 1.1, concealAmount * 0.9), mix(1.0, 0.85, concealAmount));",
          );
        } else {
          continue;
        }
        mat.uniforms.concealAmount = this.amount;
        mat.uniforms.concealClock = concealClock;
        mat.uniforms.concealTint = TINT;
        mat.needsUpdate = true;
        this.mats.push({ mat, blends: mat.transparent });
      }
    });
  }

  /** 0: in plain sight, 1: fully concealed. Blending is on only while the figure shows any concealment. */
  set(amount: number): void {
    if (amount === this.amount.value) return;
    this.amount.value = amount;
    const blend = amount > 0.001;
    for (const m of this.mats) m.mat.transparent = m.blends || blend;
  }
}
