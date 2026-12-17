// Rewrites FxMeshEngine pool shaders so a whole pool renders through one InstancedMesh
// instead of dozens of individual Mesh + ShaderMaterial nodes.

const INSTANCED_VERT_HEAD = /* glsl */ `
attribute vec3 aFxTeam;
attribute vec3 aFxAccent;
attribute vec4 aFxParam;
attribute vec4 aFxExtra;
varying vec3 vFxTeam;
varying vec3 vFxAccent;
varying vec4 vFxParam;
varying vec4 vFxExtra;
`;

const INSTANCED_VERT_MAIN = /* glsl */ `
  #ifdef USE_INSTANCING
    mat4 fxModel = modelMatrix * instanceMatrix;
  #else
    mat4 fxModel = modelMatrix;
  #endif
  vFxTeam = aFxTeam;
  vFxAccent = aFxAccent;
  vFxParam = aFxParam;
  vFxExtra = aFxExtra;
`;

/** Rewrites an FX vertex shader to transform through `modelMatrix * instanceMatrix` and pass per-instance attributes. */
export function toInstancedFxVertex(vertexShader: string): string {
  const renamed = vertexShader.replace(/\bmodelMatrix\b/g, "fxModel");
  const injected = renamed.replace(/void\s+main\s*\(\s*\)\s*\{/, (match) => `${match}\n${INSTANCED_VERT_MAIN}`);
  return `${INSTANCED_VERT_HEAD}\n${injected}`;
}

const UNIFORM_BINDINGS: readonly (readonly [RegExp, string])[] = [
  [/uniform\s+vec3\s+uTeam\s*;/, "varying vec3 vFxTeam;\n#define uTeam vFxTeam"],
  [/uniform\s+vec3\s+uAccent\s*;/, "varying vec3 vFxAccent;\n#define uAccent vFxAccent"],
  [/uniform\s+vec4\s+uParam\s*;/, "varying vec4 vFxParam;\n#define uParam vFxParam"],
  [/uniform\s+vec4\s+uExtra\s*;/, "varying vec4 vFxExtra;\n#define uExtra vFxExtra"],
];

/** Rewrites per-mesh FX uniforms (`uTeam`, `uAccent`, `uParam`, `uExtra`) into instanced varyings. */
export function toInstancedFxFragment(fragmentShader: string): string {
  let out = fragmentShader;
  for (const [pattern, replacement] of UNIFORM_BINDINGS) {
    out = out.replace(pattern, replacement);
  }
  return out;
}

/** In-place insertion sort ordering `indices[0..count)` descending by `distSq` (back-to-front alpha order). */
export function sortActiveBackToFront(indices: Int32Array, distSq: Float32Array, count: number): void {
  for (let i = 1; i < count; i++) {
    const idx = indices[i];
    const d = distSq[i];
    let j = i - 1;
    while (j >= 0 && distSq[j] < d) {
      indices[j + 1] = indices[j];
      distSq[j + 1] = distSq[j];
      j--;
    }
    indices[j + 1] = idx;
    distSq[j + 1] = d;
  }
}
