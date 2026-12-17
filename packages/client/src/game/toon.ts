// Toon shading for the optional unit models, taken from the unit models' proof scene (same shader, same helpers):
// two hard shadow steps, LED mask recoloured per team, inverted-hull outline, max-filtered LED mips, smoothed
// normals for clean terminators. For the Operative figures also the head-normal
// blend that gives anime faces one clean shadow curve, and an LED mask kept as one byte per texel with a size cap.
import * as THREE from "three";

export const toonLight = {
  dir: { value: new THREE.Vector3(-0.68, 0.58, 0.45).normalize() },
  color: { value: new THREE.Color(1.0, 0.98, 0.95) },
  shadow1: { value: new THREE.Color(0.66, 0.64, 0.78) },
  shadow2: { value: new THREE.Color(0.42, 0.4, 0.56) },
  th1: { value: 0.2 },
  th2: { value: -0.3 },
};

const toonVert = /* glsl */ `
#include <common>
#include <skinning_pars_vertex>
attribute vec3 toonNormal;
varying vec2 vUv;
varying vec3 vNormalW;
void main() {
  vUv = uv;
  vec3 objectNormal = toonNormal;
  #include <skinbase_vertex>
  #include <skinnormal_vertex>
  #include <begin_vertex>
  #include <skinning_vertex>
  vec4 wp = modelMatrix * vec4(transformed, 1.0);
  vNormalW = normalize(mat3(modelMatrix) * objectNormal);
  gl_Position = projectionMatrix * viewMatrix * wp;
}`;

const toonFrag = /* glsl */ `
uniform sampler2D baseMap;
uniform sampler2D ledMap;
uniform vec3 teamColor;
uniform float ledCore;
uniform float ledPower;
uniform float dim;
uniform vec3 lightDir;
uniform vec3 lightColor;
uniform vec3 shadow1;
uniform vec3 shadow2;
uniform float th1;
uniform float th2;
varying vec2 vUv;
varying vec3 vNormalW;
void main() {
  vec3 base = texture2D(baseMap, vUv).rgb;
  float led = texture2D(ledMap, vUv).r;
  vec3 n = normalize(vNormalW) * (gl_FrontFacing ? 1.0 : -1.0);
  float ndl = dot(n, lightDir);
  float w = max(fwidth(ndl) * 0.75, 1e-4);
  float lit = smoothstep(th1 - w, th1 + w, ndl);
  float mid = smoothstep(th2 - w, th2 + w, ndl);
  vec3 col = mix(base * shadow2, base * shadow1, mid);
  col = mix(col, base * lightColor, lit);
  vec3 ledCol = mix(teamColor, vec3(1.0), ledCore * smoothstep(0.85, 1.0, led));
  vec3 ledOff = mix(col, vec3(0.09, 0.09, 0.11), 0.75);
  col = mix(col, mix(ledOff, ledCol, ledPower), smoothstep(0.25, 0.6, led));
  gl_FragColor = vec4(col * dim, 1.0);
  #include <colorspace_fragment>
}`;

/** `ledCore`: white core of fully lit LED texels (0.25 for the unit models, 0.4 for the Operative figures as in their proof scene). */
export function createToonMaterial(baseMap: THREE.Texture, ledMap: THREE.Texture, team: THREE.Color, ledCore = 0.25): THREE.ShaderMaterial {
  return new THREE.ShaderMaterial({
    uniforms: {
      baseMap: { value: baseMap },
      ledMap: { value: ledMap },
      teamColor: { value: team.clone() },
      ledCore: { value: ledCore },
      ledPower: { value: 1.0 },
      dim: { value: 1.0 },
      lightDir: toonLight.dir,
      lightColor: toonLight.color,
      shadow1: toonLight.shadow1,
      shadow2: toonLight.shadow2,
      th1: toonLight.th1,
      th2: toonLight.th2,
    },
    vertexShader: toonVert,
    fragmentShader: toonFrag,
  });
}

const outlineVert = /* glsl */ `
#include <common>
#include <skinning_pars_vertex>
attribute vec3 outlineNormal;
uniform float widthPx;
uniform vec2 resolution;
void main() {
  vec3 objectNormal = outlineNormal;
  #include <skinbase_vertex>
  #include <skinnormal_vertex>
  #include <begin_vertex>
  #include <skinning_vertex>
  vec4 clip = projectionMatrix * modelViewMatrix * vec4(transformed, 1.0);
  vec3 nv = normalize(normalMatrix * objectNormal);
  vec2 nc = (projectionMatrix * vec4(nv, 0.0)).xy;
  float l = length(nc);
  if (l > 1e-5) clip.xy += (nc / l) * widthPx * 2.0 / resolution * clip.w;
  gl_Position = clip;
}`;

const outlineFrag = /* glsl */ `
uniform vec3 inkColor;
void main() {
  gl_FragColor = vec4(inkColor, 1.0);
  #include <colorspace_fragment>
}`;

export const outlineUniforms = {
  widthPx: { value: 1.9 },
  resolution: { value: new THREE.Vector2(1920, 1080) },
  inkColor: { value: new THREE.Color("#14111a") },
};

export function createOutlineMaterial(): THREE.ShaderMaterial {
  return new THREE.ShaderMaterial({
    uniforms: outlineUniforms,
    vertexShader: outlineVert,
    fragmentShader: outlineFrag,
    side: THREE.BackSide,
    polygonOffset: true,
    polygonOffsetFactor: 1,
    polygonOffsetUnits: 1,
  });
}

/** Max-filtered mip chain for the LED mask, so thin LED lines stay lit at game distance. */
export function maxMipLedTexture(img: HTMLImageElement | ImageBitmap): THREE.Texture {
  const W = img.width;
  const H = img.height;
  const c = document.createElement("canvas");
  c.width = W;
  c.height = H;
  const ctx = c.getContext("2d", { willReadFrequently: true }) as CanvasRenderingContext2D;
  ctx.drawImage(img as CanvasImageSource, 0, 0);
  let src = ctx.getImageData(0, 0, W, H);
  const levels: ImageData[] = [src];
  let w = W;
  let h = H;
  while (w > 1 || h > 1) {
    const nw = Math.max(1, w >> 1);
    const nh = Math.max(1, h >> 1);
    const dst = new ImageData(nw, nh);
    for (let y = 0; y < nh; y++) {
      for (let x = 0; x < nw; x++) {
        let mr = 0;
        let mg = 0;
        let mb = 0;
        for (let dy = 0; dy < 2; dy++) {
          for (let dx = 0; dx < 2; dx++) {
            const sx = Math.min(w - 1, x * 2 + dx);
            const sy = Math.min(h - 1, y * 2 + dy);
            const so = (sy * w + sx) * 4;
            mr = Math.max(mr, src.data[so]);
            mg = Math.max(mg, src.data[so + 1]);
            mb = Math.max(mb, src.data[so + 2]);
          }
        }
        const o = (y * nw + x) * 4;
        dst.data[o] = mr;
        dst.data[o + 1] = mg;
        dst.data[o + 2] = mb;
        dst.data[o + 3] = 255;
      }
    }
    levels.push(dst);
    src = dst;
    w = nw;
    h = nh;
  }
  const tex = new THREE.Texture();
  tex.image = levels[0];
  tex.mipmaps = levels as unknown as THREE.Texture["mipmaps"];
  tex.generateMipmaps = false;
  tex.minFilter = THREE.LinearMipmapLinearFilter;
  tex.magFilter = THREE.LinearFilter;
  tex.flipY = false;
  tex.colorSpace = THREE.NoColorSpace;
  tex.needsUpdate = true;
  return tex;
}

/**
 * LED mask of an Operative figure as a one-byte-per-texel texture with a max-filtered mip chain (thin lights stay
 * lit at game distance, as in maxMipLedTexture). Levels wider than `maxWidth` are pooled away: at the game camera
 * a figure is 100 to 300 pixels tall, and a quarter of the memory of an RGBA mask per level is enough.
 */
export function ledMaskTexture(img: HTMLImageElement | ImageBitmap, maxWidth: number): THREE.DataTexture {
  const W = img.width;
  const H = img.height;
  const c = document.createElement("canvas");
  c.width = W;
  c.height = H;
  const ctx = c.getContext("2d", { willReadFrequently: true }) as CanvasRenderingContext2D;
  ctx.drawImage(img as CanvasImageSource, 0, 0);
  const rgba = ctx.getImageData(0, 0, W, H).data;
  let w = W;
  let h = H;
  let src = new Uint8Array(W * H);
  for (let i = 0; i < W * H; i++) src[i] = rgba[i * 4];
  const levels: { data: Uint8Array; width: number; height: number }[] = [];
  if (w <= maxWidth) levels.push({ data: src, width: w, height: h });
  while (w > 1 || h > 1) {
    const nw = Math.max(1, w >> 1);
    const nh = Math.max(1, h >> 1);
    const dst = new Uint8Array(nw * nh);
    for (let y = 0; y < nh; y++) {
      const y0 = Math.min(h - 1, y * 2) * w;
      const y1 = Math.min(h - 1, y * 2 + 1) * w;
      for (let x = 0; x < nw; x++) {
        const x0 = Math.min(w - 1, x * 2);
        const x1 = Math.min(w - 1, x * 2 + 1);
        dst[y * nw + x] = Math.max(src[y0 + x0], src[y0 + x1], src[y1 + x0], src[y1 + x1]);
      }
    }
    src = dst;
    w = nw;
    h = nh;
    if (w <= maxWidth) levels.push({ data: dst, width: w, height: h });
  }
  const tex = new THREE.DataTexture(levels[0].data, levels[0].width, levels[0].height, THREE.RedFormat, THREE.UnsignedByteType);
  tex.mipmaps = levels as unknown as THREE.Texture["mipmaps"];
  tex.generateMipmaps = false;
  tex.minFilter = THREE.LinearMipmapLinearFilter;
  tex.magFilter = THREE.LinearFilter;
  tex.unpackAlignment = 1;
  tex.flipY = false;
  tex.colorSpace = THREE.NoColorSpace;
  tex.needsUpdate = true;
  return tex;
}

export interface HeadEllipsoid {
  /** World space, rest pose. */
  center: THREE.Vector3;
  radii: THREE.Vector3;
  neckY: number;
}

/**
 * Anime faces need simple shadow shapes: in the head region the toon normals are blended towards the normals of an
 * ellipsoid around the head, so that the terminator is one clean curve instead of following nose, brow and lips.
 * Works in world space (rest pose) and writes local normals back into `normals`.
 */
export function blendHeadNormals(mesh: THREE.Mesh, normals: Float32Array, head: HeadEllipsoid): number {
  const geo = mesh.geometry as THREE.BufferGeometry;
  const pos = geo.getAttribute("position") as THREE.BufferAttribute;
  const sk = (mesh as THREE.SkinnedMesh).isSkinnedMesh ? (mesh as THREE.SkinnedMesh) : null;
  const si = geo.getAttribute("skinIndex") as THREE.BufferAttribute | undefined;
  const sw = geo.getAttribute("skinWeight") as THREE.BufferAttribute | undefined;
  if (sk) sk.skeleton.update();
  const full = new THREE.Matrix4();
  const acc = new THREE.Matrix4();
  const tmp = new THREE.Matrix4();
  const toLocal = new THREE.Matrix3();
  const p = new THREE.Vector3();
  const e = new THREE.Vector3();
  const q = new THREE.Vector3();
  const r = head.radii;
  let touched = 0;
  for (let i = 0; i < pos.count; i++) {
    if (sk && si && sw) {
      acc.set(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
      for (let k = 0; k < 4; k++) {
        const w = sw.getComponent(i, k);
        if (w === 0) continue;
        tmp.fromArray(sk.skeleton.boneMatrices as Float32Array, si.getComponent(i, k) * 16);
        for (let c = 0; c < 16; c++) acc.elements[c] += tmp.elements[c] * w;
      }
      full.copy(mesh.matrixWorld).multiply(sk.bindMatrixInverse).multiply(acc).multiply(sk.bindMatrix);
    } else {
      full.copy(mesh.matrixWorld);
    }
    p.fromBufferAttribute(pos, i).applyMatrix4(full);
    q.subVectors(p, head.center);
    const d = Math.hypot(q.x / r.x, q.y / r.y, q.z / r.z);
    const wd = 1 - THREE.MathUtils.smoothstep(d, 1.0, 1.3);
    const wy = THREE.MathUtils.smoothstep(p.y, head.neckY, head.neckY + 0.35 * r.y);
    const w = wd * wy;
    if (w <= 0) continue;
    toLocal.setFromMatrix4(full).invert();
    e.set(q.x / (r.x * r.x), q.y / (r.y * r.y), q.z / (r.z * r.z)).applyMatrix3(toLocal).normalize();
    const nx = normals[i * 3] * (1 - w) + e.x * w;
    const ny = normals[i * 3 + 1] * (1 - w) + e.y * w;
    const nz = normals[i * 3 + 2] * (1 - w) + e.z * w;
    const l = Math.hypot(nx, ny, nz) || 1;
    normals[i * 3] = nx / l;
    normals[i * 3 + 1] = ny / l;
    normals[i * 3 + 2] = nz / l;
    touched++;
  }
  return touched;
}

/** Normals from a Taubin-smoothed copy of the mesh, welded across UV seams (positions stay untouched). */
export function smoothedNormals(geo: THREE.BufferGeometry, iterations: number): Float32Array {
  const pos = geo.getAttribute("position") as THREE.BufferAttribute;
  const n = pos.count;
  geo.computeBoundingBox();
  const size = new THREE.Vector3();
  (geo.boundingBox as THREE.Box3).getSize(size);
  const q = 1 / (size.length() * 1e-5);
  const weld = new Map<string, number>();
  const remap = new Int32Array(n);
  const P: number[] = [];
  for (let i = 0; i < n; i++) {
    const x = pos.getX(i);
    const y = pos.getY(i);
    const z = pos.getZ(i);
    const k = `${Math.round(x * q)},${Math.round(y * q)},${Math.round(z * q)}`;
    let u = weld.get(k);
    if (u === undefined) {
      u = P.length / 3;
      weld.set(k, u);
      P.push(x, y, z);
    }
    remap[i] = u;
  }
  const U = P.length / 3;
  const idx = geo.getIndex();
  const triCount = idx ? idx.count / 3 : n / 3;
  const tri = new Int32Array(triCount * 3);
  for (let t = 0; t < triCount * 3; t++) tri[t] = remap[idx ? idx.getX(t) : t];
  const nbr: Set<number>[] = Array.from({ length: U }, () => new Set<number>());
  for (let t = 0; t < triCount; t++) {
    const a = tri[t * 3];
    const b = tri[t * 3 + 1];
    const c = tri[t * 3 + 2];
    nbr[a].add(b);
    nbr[a].add(c);
    nbr[b].add(a);
    nbr[b].add(c);
    nbr[c].add(a);
    nbr[c].add(b);
  }
  let cur: Float32Array = new Float32Array(P);
  const step = (src: Float32Array, f: number): Float32Array => {
    const dst = new Float32Array(src.length);
    for (let v = 0; v < U; v++) {
      let sx = 0;
      let sy = 0;
      let sz = 0;
      const s = nbr[v];
      if (s.size === 0) {
        dst[v * 3] = src[v * 3];
        dst[v * 3 + 1] = src[v * 3 + 1];
        dst[v * 3 + 2] = src[v * 3 + 2];
        continue;
      }
      for (const w of s) {
        sx += src[w * 3];
        sy += src[w * 3 + 1];
        sz += src[w * 3 + 2];
      }
      const k = 1 / s.size;
      dst[v * 3] = src[v * 3] + f * (sx * k - src[v * 3]);
      dst[v * 3 + 1] = src[v * 3 + 1] + f * (sy * k - src[v * 3 + 1]);
      dst[v * 3 + 2] = src[v * 3 + 2] + f * (sz * k - src[v * 3 + 2]);
    }
    return dst;
  };
  for (let i = 0; i < iterations; i++) cur = step(step(cur, 0.5), -0.53);
  const N = new Float32Array(U * 3);
  for (let t = 0; t < triCount; t++) {
    const a = tri[t * 3];
    const b = tri[t * 3 + 1];
    const c = tri[t * 3 + 2];
    const ux = cur[b * 3] - cur[a * 3];
    const uy = cur[b * 3 + 1] - cur[a * 3 + 1];
    const uz = cur[b * 3 + 2] - cur[a * 3 + 2];
    const vx = cur[c * 3] - cur[a * 3];
    const vy = cur[c * 3 + 1] - cur[a * 3 + 1];
    const vz = cur[c * 3 + 2] - cur[a * 3 + 2];
    const nx = uy * vz - uz * vy;
    const ny = uz * vx - ux * vz;
    const nz = ux * vy - uy * vx;
    for (const v of [a, b, c]) {
      N[v * 3] += nx;
      N[v * 3 + 1] += ny;
      N[v * 3 + 2] += nz;
    }
  }
  const out = new Float32Array(n * 3);
  for (let i = 0; i < n; i++) {
    const u = remap[i];
    const x = N[u * 3];
    const y = N[u * 3 + 1];
    const z = N[u * 3 + 2];
    const l = Math.hypot(x, y, z) || 1;
    out[i * 3] = x / l;
    out[i * 3 + 1] = y / l;
    out[i * 3 + 2] = z / l;
  }
  return out;
}
