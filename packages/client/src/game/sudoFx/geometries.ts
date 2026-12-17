// Sculpted 3D procedural geometries for SUDO's layered anime ability VFX (zero runtime allocation):
//   - Curved 3D calligraphic crescent slash blade (basic ranged whip, melee cleave, W wide cone fan)
//   - 3D sweeping orbital calligraphy vortex ribbon (R ultimate interwoven dome, Uplink & Respawn ascending helix)
//   - 3D curved beveled 8-segment holographic loading-spinner crown/rings (with per-petal border UVs!)
//   - 3D radial asymmetric starburst dagger-spike crown (Basic hit, Melee, R per-enemy hits, Q, W, E, F, Kill)
//   - 3D multi-strand converging cyber-lance / tether beam (Basic ranged lance, Q rail-lance, F tether)
//   - 3D twin counter-winding helical plasma coils (Q rail-lance, F lock-on tether)
//   - 3D arching overhead calligraphic slam whip (E Ripple tail slam)
//   - 3D translucent energy dome & volumetric open light column
//   - 3D optical shockwave torus, 4-corner neon lock brackets, and 6-ribbon billowing dash wake
//   - Unit ground seal plane (animated circuit/spinner/key-paw ground decals & dash chevrons)
import * as THREE from "three";

const TAU = Math.PI * 2;

/**
 * Curved 3D anime calligraphic crescent slash ribbon spanning `arcRad` around +Z (facing forward) with razor
 * tapered rear tail, broad sweeping calligraphy belly, pointed leading hook tip, and 3D airfoil camber.
 * UV.x = 0..1 along sweep, UV.y = 0..1 inner-to-outer edge.
 */
export function makeSlashArcGeo(arcRad = Math.PI * 1.54, innerR = 0.22, outerR = 1.0, segs = 56, rings = 7): THREE.BufferGeometry {
  const cols = segs + 1;
  const rows = rings + 1;
  const positions = new Float32Array(cols * rows * 3);
  const uvs = new Float32Array(cols * rows * 2);
  const indices: number[] = [];

  for (let i = 0; i <= segs; i++) {
    const u = i / segs;
    const ang = (u - 0.5) * arcRad;
    // Dramatic calligraphy swell: needle rear tail -> bold wide sweeping mid-arc -> crisp pointed tip.
    const belly = Math.pow(Math.sin(u * Math.PI), 0.52) * (0.42 + 0.68 * Math.pow(u, 0.72));
    const rOut = outerR * (0.84 + 0.16 * Math.sin(u * Math.PI * 0.92));
    const rIn = rOut - (rOut - innerR) * Math.max(0.05, Math.min(1.0, belly));
    const cosA = Math.cos(ang);
    const sinA = Math.sin(ang);
    // Gentle helical lift along the sweep so top-down MOBA perspective reads full 3D depth.
    const sweepLift = (u - 0.35) * 0.26;

    for (let j = 0; j <= rings; j++) {
      const v = j / rings;
      const r = rIn + (rOut - rIn) * v;
      const camber = Math.sin(v * Math.PI) * 0.18 * belly;
      const idx = i * rows + j;
      positions[idx * 3] = sinA * r;
      positions[idx * 3 + 1] = sweepLift + camber;
      positions[idx * 3 + 2] = cosA * r;
      uvs[idx * 2] = u;
      uvs[idx * 2 + 1] = v;
    }
  }

  for (let i = 0; i < segs; i++) {
    for (let j = 0; j < rings; j++) {
      const a = i * rows + j;
      const b = (i + 1) * rows + j;
      const c = (i + 1) * rows + (j + 1);
      const d = i * rows + (j + 1);
      indices.push(a, b, c, a, c, d);
    }
  }

  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/**
 * 3D sweeping orbital calligraphy vortex ribbon spiraling around a unit sphere/cylinder (R ultimate interwoven dome
 * & Uplink/Respawn ascending helix). Wide sculptural ribbon oriented to show rich breadth from top-down camera!
 * UV.x = 0..1 along ribbon length, UV.y = 0..1 across blade width.
 */
export function makeSpiralRibbonGeo(
  turns = 1.05,
  yStart = 0.08,
  yEnd = 0.95,
  radiusStart = 0.68,
  radiusEnd = 1.12,
  width = 0.38,
  segs = 60,
): THREE.BufferGeometry {
  const positions = new Float32Array((segs + 1) * 2 * 3);
  const uvs = new Float32Array((segs + 1) * 2 * 2);
  const indices: number[] = [];

  for (let i = 0; i <= segs; i++) {
    const u = i / segs;
    const ang = u * TAU * turns;
    const r = radiusStart + (radiusEnd - radiusStart) * Math.sin(u * Math.PI * 0.88) + 0.10 * Math.sin(u * Math.PI * 2.0);
    const y = yStart + (yEnd - yStart) * u + 0.14 * Math.sin(u * Math.PI);
    const cx = Math.cos(ang) * r;
    const cz = Math.sin(ang) * r;
    // Broad sweeping calligraphy swell tapering cleanly to fine points at both ends.
    const w = width * Math.max(0.04, Math.pow(Math.sin(u * Math.PI), 0.52));
    // Tilt ribbon blade strongly into horizontal+radial plane so top-down MOBA camera sees lush thick ribbons!
    const nx = Math.cos(ang) * 0.82;
    const ny = 0.57;
    const nz = Math.sin(ang) * 0.82;

    const i0 = i * 2;
    const i1 = i0 + 1;
    positions[i0 * 3] = cx - nx * w;
    positions[i0 * 3 + 1] = y - ny * w * 0.48;
    positions[i0 * 3 + 2] = cz - nz * w;
    uvs[i0 * 2] = u;
    uvs[i0 * 2 + 1] = 0;

    positions[i1 * 3] = cx + nx * w;
    positions[i1 * 3 + 1] = y + ny * w * 0.48;
    positions[i1 * 3 + 2] = cz + nz * w;
    uvs[i1 * 2] = u;
    uvs[i1 * 2 + 1] = 1;
  }

  for (let i = 0; i < segs; i++) {
    const a = i * 2;
    const b = a + 1;
    const c = a + 3;
    const d = a + 2;
    indices.push(a, b, c, a, c, d);
  }

  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/**
 * 3D curved beveled 8-segment holographic loading-spinner crown/ring — SUDO's iconic tail-emitter silhouette!
 * Each of the 8 curved petals is subdivided along its arc with UV.x = k + localU (k in 0..7, localU in 0..1)
 * and UV.y = 0..1 (inner-to-outer edge) so SPINNER_FRAG renders luminous neon edges & translucent holographic centers.
 */
export function makeSpinnerRingGeo(innerR = 0.56, outerR = 1.0, thickness = 0.085, gapFrac = 0.22): THREE.BufferGeometry {
  const segCount = 8;
  const arcSub = 4;
  const positions: number[] = [];
  const uvs: number[] = [];
  const indices: number[] = [];
  let baseVert = 0;

  const pushQuad = (a: number, b: number, c: number, d: number) => {
    indices.push(a, b, c, a, c, d);
  };

  for (let k = 0; k < segCount; k++) {
    const step = TAU / segCount;
    const halfArc = step * 0.5 * (1 - gapFrac);
    const mid = k * step;
    const a0 = mid - halfArc;
    const a1 = mid + halfArc;
    const hy = thickness * 0.5;

    // Top curved arc strip (arcSub+1 columns x 2 radial rows)
    const topBase = baseVert;
    for (let s = 0; s <= arcSub; s++) {
      const f = s / arcSub;
      const a = a0 + (a1 - a0) * f;
      const ca = Math.cos(a), sa = Math.sin(a);
      const u = k + f * 0.998 + 0.001;
      positions.push(ca * innerR, hy, sa * innerR);
      uvs.push(u, 0);
      positions.push(ca * outerR, hy, sa * outerR);
      uvs.push(u, 1);
    }
    for (let s = 0; s < arcSub; s++) {
      const a = topBase + s * 2;
      pushQuad(a, a + 1, a + 3, a + 2);
    }
    baseVert += (arcSub + 1) * 2;

    // Bottom curved arc strip
    const botBase = baseVert;
    for (let s = 0; s <= arcSub; s++) {
      const f = s / arcSub;
      const a = a0 + (a1 - a0) * f;
      const ca = Math.cos(a), sa = Math.sin(a);
      const u = k + f * 0.998 + 0.001;
      positions.push(ca * innerR, -hy, sa * innerR);
      uvs.push(u, 0);
      positions.push(ca * outerR, -hy, sa * outerR);
      uvs.push(u, 1);
    }
    for (let s = 0; s < arcSub; s++) {
      const a = botBase + s * 2;
      pushQuad(a, a + 2, a + 3, a + 1);
    }
    baseVert += (arcSub + 1) * 2;

    // Outer & inner vertical bevel rims so tilted rings catch bold 3D neon edges from any camera angle
    const rimBase = baseVert;
    for (let s = 0; s <= arcSub; s++) {
      const f = s / arcSub;
      const a = a0 + (a1 - a0) * f;
      const ca = Math.cos(a), sa = Math.sin(a);
      const u = k + f * 0.998 + 0.001;
      positions.push(ca * outerR, -hy, sa * outerR);
      uvs.push(u, 1);
      positions.push(ca * outerR, hy, sa * outerR);
      uvs.push(u, 1);
    }
    for (let s = 0; s < arcSub; s++) {
      const a = rimBase + s * 2;
      pushQuad(a, a + 2, a + 3, a + 1);
    }
    baseVert += (arcSub + 1) * 2;

    // Leading & trailing end caps
    for (const endIdx of [0, 1]) {
      const a = endIdx === 0 ? a0 : a1;
      const ca = Math.cos(a), sa = Math.sin(a);
      const u = k + (endIdx === 0 ? 0.002 : 0.998);
      const cBase = baseVert;
      positions.push(ca * innerR, -hy, sa * innerR);
      uvs.push(u, 0);
      positions.push(ca * outerR, -hy, sa * outerR);
      uvs.push(u, 1);
      positions.push(ca * outerR, hy, sa * outerR);
      uvs.push(u, 1);
      positions.push(ca * innerR, hy, sa * innerR);
      uvs.push(u, 0);
      pushQuad(cBase, cBase + 1, cBase + 2, cBase + 3);
      baseVert += 4;
    }
  }

  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.Float32BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.Float32BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/**
 * 3D Radial Asymmetric Anime Impact Starburst Spike Crown (18 razor-tapered 3D dagger spikes shooting outward
 * from a tight hot center — leaves figures & health bars 100% readable through the open gaps between spikes!).
 * UV.x = 0 (center core) .. 1 (needle tip), UV.y = 0..1 across spike width.
 */
export function makeStarburstSpikesGeo(spikeCount = 22): THREE.BufferGeometry {
  const positions: number[] = [];
  const uvs: number[] = [];
  const indices: number[] = [];
  let vBase = 0;

  // Deterministic asymmetric razor-needle lengths & slender widths so targets stay crystal clear between electric spikes!
  const lengths = [1.85, 0.92, 1.48, 0.78, 1.92, 1.05, 1.62, 0.76, 1.78, 0.96, 1.44, 0.84, 1.88, 1.02, 1.54, 0.80, 1.72, 0.98, 1.58, 0.86, 1.68, 0.90];
  const widths = [0.056, 0.036, 0.048, 0.032, 0.060, 0.038, 0.050, 0.032, 0.054, 0.036, 0.046, 0.034, 0.058, 0.038, 0.048, 0.032, 0.052, 0.036, 0.048, 0.034, 0.052, 0.036];

  for (let i = 0; i < spikeCount; i++) {
    const a = (i / spikeCount) * TAU + ((i * 1.618) % 1 - 0.5) * 0.16;
    const len = lengths[i % lengths.length];
    const halfW = widths[i % widths.length];
    // Tilt spikes slightly in a camera-friendly fan (~52 deg from horizontal) so top-down MOBA camera sees full radial rays!
    const elev = Math.sin(a * 2.0 + i * 0.7) * 0.34;
    const dx = Math.cos(a);
    const dz = Math.sin(a);
    const dy = elev;
    const invL = 1 / Math.hypot(dx, dy, dz);
    const ux = dx * invL, uy = dy * invL, uz = dz * invL;

    // Perpendicular tangent in the fan plane for crisp blade width
    const px = -uz, py = 0.25, pz = ux;
    const pInv = 1 / Math.hypot(px, py, pz);
    const tx = px * pInv, ty = py * pInv, tz = pz * pInv;

    // Crossed perpendicular plane so spike is visible from both oblique and straight-down angles
    const qx = uy * tz - uz * ty;
    const qy = uz * tx - ux * tz;
    const qz = ux * ty - uy * tx;

    const midDist = len * 0.24;
    for (const [bx, by, bz] of [
      [tx * halfW, ty * halfW, tz * halfW],
      [qx * halfW * 0.75, qy * halfW * 0.75, qz * halfW * 0.75],
    ]) {
      // 4-vertex tapered diamond-dagger blade: center(0) -> left mid(1) -> tip(2) -> right mid(3)
      positions.push(0, 0, 0);
      uvs.push(0, 0.5);

      positions.push(ux * midDist - bx, uy * midDist - by, uz * midDist - bz);
      uvs.push(0.24, 0);

      positions.push(ux * len, uy * len, uz * len);
      uvs.push(1.0, 0.5);

      positions.push(ux * midDist + bx, uy * midDist + by, uz * midDist + bz);
      uvs.push(0.24, 1);

      indices.push(vBase, vBase + 1, vBase + 2, vBase, vBase + 2, vBase + 3);
      vBase += 4;
    }
  }

  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.Float32BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.Float32BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/** Smooth 3D energy hemisphere dome (radius 1, height 1) with polar UVs for plasma flow & Fresnel shells. */
export function makeDomeGeo(radialSegs = 40, heightSegs = 18): THREE.BufferGeometry {
  return new THREE.SphereGeometry(1, radialSegs, heightSegs, 0, TAU, 0, Math.PI * 0.52);
}

/** Volumetric tapered open cylinder shell (radius 1 at base, height 1 upward along +Y) for beams & Uplink columns. */
export function makeColumnGeo(topScale = 0.86, radialSegs = 36, heightSegs = 8): THREE.BufferGeometry {
  const geo = new THREE.CylinderGeometry(topScale, 1.0, 1.0, radialSegs, heightSegs, true);
  geo.translate(0, 0.5, 0);
  return geo;
}

/**
 * One arch of a dome: a ribbon on the unit circle around +Y, centred on +Z, that leaves the ground at one side,
 * rises to height 1 over the middle and comes down at the other side. Its blade leans outward, so the match
 * camera sees it broadside. UV.x along the arch, UV.y from the lower to the upper edge.
 */
export function makeDomeArcGeo(spanRad = Math.PI * 1.15, width = 0.2, segs = 56): THREE.BufferGeometry {
  const positions = new Float32Array((segs + 1) * 2 * 3);
  const uvs = new Float32Array((segs + 1) * 2 * 2);
  const indices: number[] = [];
  for (let i = 0; i <= segs; i++) {
    const u = i / segs;
    const ang = (u - 0.5) * spanRad;
    const rise = Math.pow(Math.sin(u * Math.PI), 0.8);
    const half = width * Math.max(0.03, Math.pow(Math.sin(u * Math.PI), 0.6));
    const cx = Math.sin(ang);
    const cz = Math.cos(ang);
    // The blade turns from lying flat at the feet of the arch to standing at its crown.
    const outward = 0.9 - 0.5 * rise;
    const upward = 0.35 + 0.6 * rise;
    for (let j = 0; j < 2; j++) {
      const sgn = j === 0 ? -1 : 1;
      const k = (i * 2 + j) * 3;
      positions[k] = cx * (1 + sgn * half * outward);
      positions[k + 1] = 0.04 + rise + sgn * half * upward;
      positions[k + 2] = cz * (1 + sgn * half * outward);
      uvs[(i * 2 + j) * 2] = u;
      uvs[(i * 2 + j) * 2 + 1] = j;
    }
    if (i < segs) indices.push(i * 2, i * 2 + 1, i * 2 + 3, i * 2, i * 2 + 3, i * 2 + 2);
  }
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/**
 * A blade of the cone sweep: it leaves the caster (origin) along one edge of a 60 degree cone around +Z, reaches
 * the unit arc early and then hooks across along the arc to the other edge, widest in the hook: a crescent that
 * hugs the arc. Scale x for other cone angles, mirror x for the opposite swing. UV.x from the caster to the tip,
 * UV.y across.
 */
export function makeFanBladeGeo(segs = 44): THREE.BufferGeometry {
  const positions = new Float32Array((segs + 1) * 2 * 3);
  const uvs = new Float32Array((segs + 1) * 2 * 2);
  const indices: number[] = [];
  const half = Math.PI / 6;
  for (let i = 0; i <= segs; i++) {
    const u = i / segs;
    const r = 0.12 + 0.8 * Math.pow(u, 0.55);
    const swing = Math.min(1, Math.max(0, (u - 0.22) / 0.78));
    const ang = half * (-0.84 + 1.66 * swing * swing * (3 - 2 * swing));
    const w = 0.24 * Math.max(0.04, Math.pow(Math.sin(u * Math.PI), 0.6)) * (0.3 + 0.7 * Math.sin(Math.min(1, u * 1.25) * Math.PI * 0.5));
    const cx = Math.sin(ang) * r;
    const cz = Math.cos(ang) * r;
    // Across the blade is along the radius: the blade's outer edge is the one nearer the arc.
    const tx = Math.sin(ang);
    const tz = Math.cos(ang);
    const lift = 0.12 * Math.sin(u * Math.PI);
    for (let j = 0; j < 2; j++) {
      const sgn = j === 0 ? -1 : 1;
      const k = (i * 2 + j) * 3;
      positions[k] = cx + tx * w * sgn;
      positions[k + 1] = lift + 0.25 * w * sgn;
      positions[k + 2] = cz + tz * w * sgn;
      uvs[(i * 2 + j) * 2] = u;
      uvs[(i * 2 + j) * 2 + 1] = j;
    }
    if (i < segs) indices.push(i * 2, i * 2 + 1, i * 2 + 3, i * 2, i * 2 + 3, i * 2 + 2);
  }
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/**
 * Four slim corner brackets of a square in the XY plane (half size 1), each an L of two bars. Stood up and leaned
 * toward the camera they frame a figure without covering it. UV.x along each bar, UV.y across.
 */
export function makeCornerBracketsGeo(arm = 0.42, thick = 0.07): THREE.BufferGeometry {
  const positions: number[] = [];
  const uvs: number[] = [];
  const indices: number[] = [];
  const bar = (x0: number, y0: number, x1: number, y1: number): void => {
    const base = positions.length / 3;
    const dx = x1 - x0;
    const dy = y1 - y0;
    const l = Math.hypot(dx, dy) || 1;
    const nx = (-dy / l) * thick * 0.5;
    const ny = (dx / l) * thick * 0.5;
    positions.push(x0 - nx, y0 - ny, 0, x0 + nx, y0 + ny, 0, x1 - nx, y1 - ny, 0, x1 + nx, y1 + ny, 0);
    uvs.push(0.2, 0, 0.2, 1, 0.8, 0, 0.8, 1);
    indices.push(base, base + 1, base + 3, base, base + 3, base + 2);
  };
  for (const [sx, sy] of [[1, 1], [-1, 1], [1, -1], [-1, -1]]) {
    bar(sx, sy, sx - sx * arm, sy);
    bar(sx, sy, sx, sy - sy * arm);
  }
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.Float32BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.Float32BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/**
 * A needle along +Z from z=0 to z=1: thin at the hand, widest shortly before the tip, closed at the tip. Two crossed
 * blades, so it has width from the match camera and from the side. UV.x along, UV.y across.
 */
export function makeLanceGeo(segs = 14): THREE.BufferGeometry {
  const positions: number[] = [];
  const uvs: number[] = [];
  const indices: number[] = [];
  let base = 0;
  for (const [ax, ay] of [
    [1, 0],
    [0, 1],
  ]) {
    for (let i = 0; i <= segs; i++) {
      const u = i / segs;
      const half = 0.5 * (0.12 + 0.88 * Math.pow(u, 1.4)) * Math.min(1, (1 - u) * 9);
      positions.push(-ax * half, -ay * half, u, ax * half, ay * half, u);
      uvs.push(u, 0, u, 1);
    }
    for (let i = 0; i < segs; i++) {
      const a = base + i * 2;
      indices.push(a, a + 1, a + 3, a, a + 3, a + 2);
    }
    base += (segs + 1) * 2;
  }
  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.Float32BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.Float32BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/**
 * Twin counter-winding 3D helical plasma ribbons coiling around the +Z axis (z=0..1) for Q (`needle`) & F (`contact`)!
 * Matches the coiled neon strands wrapping the beam in keyart/q_line.png & keyart/f_target.png.
 */
export function makeHelixBeamGeo(turns = 2.4, radius = 0.50, width = 0.26, segs = 48): THREE.BufferGeometry {
  const positions: number[] = [];
  const uvs: number[] = [];
  const indices: number[] = [];
  let vBase = 0;

  for (let h = 0; h < 2; h++) {
    const phase = h * Math.PI;
    const dir = h === 0 ? 1 : -1;
    for (let i = 0; i <= segs; i++) {
      const u = i / segs;
      const env = Math.pow(Math.sin(u * Math.PI), 0.55);
      const r = radius * (0.28 + 0.72 * env);
      const a = u * TAU * turns * dir + phase;
      const cx = Math.cos(a) * r;
      const cy = Math.sin(a) * r * 0.72;
      const w = width * (0.35 + 0.65 * env);
      // Orient ribbon normal mostly vertical so top-down MOBA camera sees rich curved helix strands!
      const nx = Math.cos(a) * 0.85;
      const ny = 0.52;
      positions.push(cx - nx * w, cy - ny * w * 0.5, u);
      uvs.push(u, 0);
      positions.push(cx + nx * w, cy + ny * w * 0.5, u);
      uvs.push(u, 1);
    }
    for (let i = 0; i < segs; i++) {
      const a = vBase + i * 2;
      indices.push(a, a + 1, a + 3, a, a + 3, a + 2);
    }
    vBase += (segs + 1) * 2;
  }

  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.Float32BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.Float32BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/**
 * Dramatic arching 3D overhead calligraphic whip ribbon curving from shooter (z=0, y=1.1) up into the sky
 * (y=3.3) and slamming vertically into target center (z=1, y=0.15) — matching keyart/e_circle.png!
 */
export function makeOverheadWhipGeo(segs = 44): THREE.BufferGeometry {
  // Arches HIGH & NORTH (+X local maps to -Z screen-NORTH when aiming right!) above SUDO's head into target center!
  const strands: { dx: number; dy: number; w: number }[] = [
    { dx: 0.0, dy: 0.0, w: 0.42 },
    { dx: 0.26, dy: 0.18, w: 0.26 },
  ];
  const positions: number[] = [];
  const uvs: number[] = [];
  const indices: number[] = [];
  let vBase = 0;

  for (const s of strands) {
    for (let i = 0; i <= segs; i++) {
      const u = i / segs;
      // Sweeping parabolic whip arch looping gracefully back/up over SUDO's head then diving hard into z=1!
      const arch = Math.sin(u * Math.PI);
      const z = u - 0.24 * Math.sin(u * Math.PI * 2.0) * (1.0 - u);
      const x = 1.06 * Math.pow(arch, 0.78) + s.dx * arch;
      const y = 1.02 * (1.0 - u) + 0.14 * u + 3.15 * Math.pow(arch, 0.78) + s.dy * arch;
      const w = s.w * Math.max(0.06, Math.pow(Math.sin(u * Math.PI), 0.44) * (0.48 + 0.62 * u));
      positions.push(x - w, y, z);
      uvs.push(u, 0);
      positions.push(x + w, y + w * 0.22, z);
      uvs.push(u, 1);
    }
    for (let i = 0; i < segs; i++) {
      const a = vBase + i * 2;
      indices.push(a, a + 1, a + 3, a, a + 3, a + 2);
    }
    vBase += (segs + 1) * 2;
  }

  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.Float32BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.Float32BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/**
 * The dash wake along +Z from the launch point (z=0) to the figure (z=1): one ribbon arching over the path on its
 * far side, one skimming the road on the near side, and a thin outer streak. They taper to nothing at both ends.
 */
export function makeDashRibbonGeo(segs = 38): THREE.BufferGeometry {
  const ribbons: { side: number; archX: number; archY: number; z0: number; z1: number; y0: number; y1: number; w: number }[] = [
    { side: 1, archX: 1.05, archY: 0.62, z0: -0.12, z1: 0.9, y0: 0.9, y1: 1.05, w: 0.44 },
    { side: -1, archX: -0.72, archY: 0.16, z0: -0.06, z1: 0.9, y0: 0.5, y1: 0.66, w: 0.34 },
    { side: 1, archX: 1.42, archY: 0.5, z0: -0.3, z1: 0.72, y0: 0.86, y1: 1.0, w: 0.1 },
  ];

  const vertsPerRibbon = (segs + 1) * 2;
  const positions = new Float32Array(ribbons.length * vertsPerRibbon * 3);
  const uvs = new Float32Array(ribbons.length * vertsPerRibbon * 2);
  const indices: number[] = [];

  for (let r = 0; r < ribbons.length; r++) {
    const rb = ribbons[r];
    const base = r * vertsPerRibbon;
    for (let i = 0; i <= segs; i++) {
      const u = i / segs;
      const arch = Math.sin(u * Math.PI);
      const cx = rb.archX * Math.pow(arch, 0.78) * (1.0 - u * 0.42);
      const cy = rb.y0 + (rb.y1 - rb.y0) * u + rb.archY * arch * (1.0 - u * 0.30);
      const cz = rb.z0 + (rb.z1 - rb.z0) * u;
      // Wide dramatic calligraphic swell across the mid-wake, needle tapered behind launch & into SUDO's lunge.
      const w = rb.w * Math.max(0.05, Math.pow(Math.sin(u * Math.PI), 0.48) * (0.42 + 0.68 * u));
      const nx = 0.88 * (rb.side === 0 ? 1 : rb.side);
      const ny = 0.48;

      const i0 = base + i * 2;
      const i1 = i0 + 1;
      positions[i0 * 3] = cx - nx * w;
      positions[i0 * 3 + 1] = cy - ny * w * 0.42;
      positions[i0 * 3 + 2] = cz;
      uvs[i0 * 2] = u;
      uvs[i0 * 2 + 1] = 0;

      positions[i1 * 3] = cx + nx * w;
      positions[i1 * 3 + 1] = cy + ny * w * 0.42;
      positions[i1 * 3 + 2] = cz;
      uvs[i1 * 2] = u;
      uvs[i1 * 2 + 1] = 1;
    }
    for (let i = 0; i < segs; i++) {
      const a = base + i * 2;
      indices.push(a, a + 1, a + 3, a, a + 3, a + 2);
    }
  }

  const geo = new THREE.BufferGeometry();
  geo.setAttribute("position", new THREE.BufferAttribute(positions, 3));
  geo.setAttribute("uv", new THREE.BufferAttribute(uvs, 2));
  geo.setIndex(indices);
  geo.computeVertexNormals();
  return geo;
}

/** Unit ground plane lying in XZ ([-1, 1] x [-1, 1]) for animated ground seals, craters, and dash chevron tracks. */
export function makeGroundSealGeo(): THREE.BufferGeometry {
  const geo = new THREE.PlaneGeometry(2, 2);
  geo.rotateX(-Math.PI / 2);
  return geo;
}
