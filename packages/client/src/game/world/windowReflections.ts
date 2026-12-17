import * as THREE from "three";
import { buildingLights } from "./buildings/windowSockets.ts";
import type { ScreenQuery, LampPoint } from "./lightScreens.ts";
import type { BuildingPlace } from "./buildings/layout.ts";
import type { Fixture } from "./fixtures.ts";
import { canvasBrush } from "./paint.ts";
import type { Placement } from "./placements.ts";
import { PITCH } from "./plates/layout.ts";
import type { LampSite } from "./lampSites.ts";
import { bayPoint } from "./shopPlan.ts";

/** Deterministic Amber & Cobalt colour script for curbside bollard lanterns (strictly zero team magenta/lime). */
export function bollardColorRgb(x: number, y: number): readonly [number, number, number] {
  // Keep District bottom-lane foreground south-rail pillar lanterns warm golden-amber like keyart_a.
  if (y > 130.0 && y < 133.5 && x >= 100.0 && x <= 140.0) return [255, 174, 48];
  // The low lanterns on the curb wall before the two flagship fronts are warm as well.
  if (y > 118.0 && y < 118.5 && x >= 100.0 && x <= 140.0) return [255, 174, 48];
  const h = Math.abs(Math.round(x * 7 + y * 13)) % 20;
  return h < 13 ? [255, 168, 52] : h < 18 ? [38, 206, 255] : [132, 206, 255];
}

export const SIGN_GLOW_RGB: Record<string, readonly [number, number, number]> = {
  sign_bao: [255, 134, 34],
  sign_sirene: [36, 174, 255],
  sign_opaline: [138, 204, 255],
  sign_meridian: [255, 68, 54],
  sign_gloss: [38, 214, 255],
  sign_everrest: [255, 102, 54],
  sign_overvolt: [32, 204, 255],
  sign_kestrel: [42, 166, 255],
  sign_shop: [255, 174, 48],
  sign_blade_opaline: [136, 198, 255],
  sign_blade_bao: [255, 112, 34],
  sign_blade_sirene: [36, 186, 255],
  sign_credence: [255, 182, 54],
};

/** The sign colour of each of the four later fronts, for the light of its middle bay on the ground. */
const LATER_FRONT_GLOW: Record<string, readonly [number, number, number]> = {
  hero_everrest_front: [255, 124, 48],
  hero_opaline_front: [150, 212, 255],
  hero_higgsfield_front: [209, 254, 23],
  hero_gloss_front: [38, 214, 255],
  hero_longwave_front: [255, 196, 64],
};

/** Enrich warm/cool window light into deep jewel-toned amber & electric cobalt instead of muddy pale beige. */
function enrichWindowRgb(rgb: readonly [number, number, number]): readonly [number, number, number] {
  const [r, g, b] = rgb;
  const mx = Math.max(r, g, b, 1);
  const mn = Math.min(r, g, b);
  if (r > b + 24) {
    return [255, Math.round(Math.max(82, g * 0.68)), Math.round(Math.max(12, b * 0.28))];
  }
  if (b >= r - 12 && g > 155) {
    return [Math.round(Math.max(18, r * 0.22)), Math.round(Math.min(208, g * 0.80)), 255];
  }
  const boost = 1.38;
  const mid = (mx + mn) * 0.5;
  return [
    Math.round(Math.min(255, Math.max(0, mid + (r - mid) * boost))),
    Math.round(Math.min(255, Math.max(0, mid + (g - mid) * boost))),
    Math.round(Math.min(255, Math.max(0, mid + (b - mid) * boost))),
  ];
}

/**
 * Local ground light-spill map from real measured windows, mounted glowing signs, streetlamps, rail lenses,
 * and base deck guides. Strictly occluded against every solid wall and building so light never pierces barriers
 * or runs across open streets without a nearby visible emitter.
 *
 * On High and Medium, real-time 3D planar reflections (streetOptics.ts) provide pitch-independent specular reflections
 * while this map supplies grounded local curb bounce. On Low, this map also supplies compact soft-compressed road pools.
 */
export function windowReflections(
  width: number,
  depth: number,
  fixtures: Map<Placement, Fixture>,
  buildings: readonly BuildingPlace[],
  lanterns: readonly LampSite[],
  guides: readonly { x: number; y: number }[],
  screens: ScreenQuery,
) {
  const ppm = 8;
  const cw = Math.round(width * ppm);
  const ch = Math.round(depth * ppm);
  const g = canvasBrush(cw, ch);
  g.scale(ppm, ppm);
  g.fillStyle = "#000";
  g.fillRect(0, 0, width, depth);
  // Use screen-like soft accumulation via bounded per-emitter alpha + final tone pass on a separate output canvas
  // so overlapping windows on wide storefronts (e.g. Credence) never clip into a solid yellow blob.
  const out = canvasBrush(cw, ch);
  g.globalCompositeOperation = "lighter";

  function pool(
    x: number,
    z: number,
    rx: number,
    rz: number,
    rgb: string,
    power: number,
    turn = 0,
    source?: LampPoint,
    fullSolid = true,
  ): void {
    if (power <= 0.006) return;
    if (source && fullSolid && screens.blocked(source.x, source.z, x, z)) return;
    g.save();
    if (source) {
      const reach = Math.max(rx, rz);
      for (const q of screens(source, x, z, reach, fullSolid)) {
        g.beginPath();
        g.rect(x - reach, z - reach, 2 * reach, 2 * reach);
        g.moveTo(q[0], q[1]);
        g.lineTo(q[2], q[3]);
        g.lineTo(q[4], q[5]);
        g.lineTo(q[6], q[7]);
        g.closePath();
        g.clip("evenodd");
      }
    }
    g.translate(x, z);
    g.rotate(turn);
    g.scale(rx, rz);
    const p = Math.min(0.68, power);
    const gradient = g.createRadialGradient(0, 0, 0, 0, 0, 1);
    gradient.addColorStop(0, `rgba(${rgb},${p})`);
    gradient.addColorStop(0.42, `rgba(${rgb},${p * 0.48})`);
    gradient.addColorStop(0.76, `rgba(${rgb},${p * 0.14})`);
    gradient.addColorStop(1, `rgba(${rgb},0)`);
    g.fillStyle = gradient;
    g.fillRect(-1, -1, 2, 2);
    g.restore();
  }

  /** Project a real emitter (measured window, mounted sign, or street fixture) as a grounded curb apron + bounded pool. */
  function projectEmitter(
    x: number,
    y: number,
    z: number,
    nx: number,
    nz: number,
    w: number,
    h: number,
    rgb: readonly [number, number, number],
    power: number,
  ): void {
    const col = rgb.join(",");
    const src: LampPoint = { x, y, z };
    const southEdge = nz < -0.15;
    const sideAlley = Math.abs(nx) > 0.55 && Math.abs(nz) < 0.55;
    // 1. Short grounded curb/sidewalk diffuse spill right in front of the actual emitter (strictly wall-occluded).
    const throwDist = southEdge ? Math.min(2.1, 0.72 + y * 0.34) : Math.min(2.05, 0.62 + y * 0.34);
    const apronX = x + nx * throwDist;
    const apronZ = z + nz * throwDist;
    const apronRx = southEdge ? (0.72 + w * 0.36) : (0.72 + w * 0.44);
    const apronRz = southEdge ? Math.min(2.3, 1.05 + y * 0.36) : Math.min(2.35, 1.02 + y * 0.36);
    pool(apronX, apronZ, apronRx, apronRz, col, power * (southEdge ? 0.38 : 0.40), -Math.atan2(nx, nz), src, true);

    // 2. East/west-facing alley emitters (e.g. SERVICE 01 & District central alley throat):
    // project warm/cyan wet puddles across the alley floor AND softly down the alley mouth toward the main lane.
    if (sideAlley) {
      const alleyOut = Math.min(4.2, 1.45 + y * 0.58);
      pool(x + nx * alleyOut, z + 0.85, Math.min(3.4, 1.45 + h * 0.48), Math.max(1.45, 1.10 + w * 0.45), col, power * 0.62, 0, src, true);
      pool(x + nx * (alleyOut * 1.35), z + 3.85, Math.min(2.8, 1.20 + h * 0.38), 3.95, col, power * 0.36, 0, src, true);
      return;
    }

    // 3. South-curb street-facing fixtures: subtle northward road-shoulder puddle bounce (strictly wall-occluded).
    if (southEdge) {
      const northReach = Math.min(3.4, 1.35 + y * 0.52);
      pool(x + nx * 0.35, z - northReach, Math.max(0.62, Math.min(1.85, 0.55 + w * 0.34)), Math.min(2.6, 1.10 + y * 0.32), col, power * 0.42, 0, src, true);
      return;
    }

    // 4. Crisp narrow vertical wet-asphalt reflection column directly below visible south-facing lane/base emitters
    // (narrower horizontal width leaves velvety dark obsidian gaps between alternating amber & cobalt columns!).
    const facing = Math.max(0, Math.min(1, nz * 1.25 + 0.30));
    if (facing <= 0.04) return;
    const mirrorOffset = Math.min(8.6, 0.90 + (y / Math.tan(PITCH)) * 1.62);
    const rxMain = Math.max(0.54, Math.min(1.62, 0.44 + w * 0.30));
    const rzMain = Math.min(6.8, 2.05 + h * 0.76 + y * 0.55);
    pool(x + nx * 0.35, z + mirrorOffset, rxMain, rzMain, col, power * facing * 0.62, 0, src, true);
    // Elongated liquid shimmer tail tapering smoothly toward the south curb
    pool(x + nx * 0.35, z + mirrorOffset + rzMain * 0.56, rxMain * 0.78, rzMain * 0.88, col, power * facing * 0.28, 0, src, true);
  }

  function lightLanterns(): void {
    for (const lamp of lanterns) {
      const h = lamp.bottom + 0.82 * lamp.height;
      const rgb = lamp.amber ? "255,166,58" : "44,174,255";
      const src: LampPoint = { x: lamp.x, y: h, z: lamp.y };
      // Warm pool illuminating the near sidewalk, railings, planters, and curb shoulder.
      pool(lamp.x, lamp.y, 1.85, 1.95, rgb, lamp.amber ? 0.42 : 0.28, 0, src, true);
      // Short grounded wet reflection pool toward the road (occluded by solid walls).
      const zRef = lamp.y + Math.min(2.6, h / Math.tan(PITCH));
      pool(lamp.x, zRef, 0.52, Math.min(2.4, 1.15 + h * 0.32), rgb, lamp.amber ? 0.46 : 0.32, 0, src, true);
    }
  }

  function compressOutput(): void {
    // Hue-preserving soft roll-off over the accumulated canvas prevents additive saturation into solid yellow blobs.
    const srcImg = g.getImageData(0, 0, cw, ch);
    const dstImg = out.createImageData(cw, ch);
    const s = srcImg.data;
    const d = dstImg.data;
    for (let i = 0; i < s.length; i += 4) {
      const r = s[i] / 255;
      const gr = s[i + 1] / 255;
      const b = s[i + 2] / 255;
      const mx = r > gr ? (r > b ? r : b) : (gr > b ? gr : b);
      if (mx <= 0.002) {
        d[i] = d[i + 1] = d[i + 2] = 0;
        d[i + 3] = 255;
        continue;
      }
      // Smooth knee: linear for gentle pools, smoothly compressed above 0.55 so stacked windows never clip white/yellow.
      const k = mx / (1.0 + mx * 0.55) / mx;
      d[i] = Math.min(255, Math.round(r * k * 255));
      d[i + 1] = Math.min(255, Math.round(gr * k * 255));
      d[i + 2] = Math.min(255, Math.round(b * k * 255));
      d[i + 3] = 255;
    }
    out.putImageData(dstImg, 0, 0);
  }

  const texture = new THREE.CanvasTexture(out.canvas);
  texture.flipY = false;
  const waiting = new Map<string, BuildingPlace[]>();
  for (const building of buildings) {
    const sites = waiting.get(building.kind);
    if (sites) sites.push(building);
    else waiting.set(building.kind, [building]);
  }

  function illuminate(site: BuildingPlace): void {
    // Strictly emit ONLY from measured lit window sockets on the actual building GLB (no fake phantom brand light).
    const lights = buildingLights(site);
    const norm = lights.length > 6 ? 6 / lights.length : 1;
    for (const light of lights) {
      const area = Math.min(1.25, Math.sqrt(light.width * light.height));
      const power = light.power * (0.34 + 0.44 * area) * (0.55 + 0.45 * norm);
      projectEmitter(
        light.x, light.y, light.z,
        light.nx, light.nz,
        light.width, light.height,
        enrichWindowRgb(light.rgb),
        power,
      );
    }
  }

  const queue: BuildingPlace[] = [];
  let dirty = false;
  let lastUpload = 0;
  let lanternsLit = false;
  let guidesLit = false;

  return {
    texture,
    /** Socket positions come from the amber/cyan lens texels of the installed wall castings. */
    lightRail(sites: readonly Placement[], source: string, stretch: number) {
      const sockets = source === "wall_4m" ? [[-0.89, 0.50, -0.038], [0.99, 0.50, -0.10]] : [[-0.05, 0.51, -0.061]];
      for (const wall of sites) {
        const fixture = fixtures.get(wall);
        if (!fixture) continue;
        const c = Math.cos(wall.yaw);
        const s = Math.sin(wall.yaw);
        const nx = Math.sin(wall.yaw);
        const nz = Math.cos(wall.yaw);
        for (const [lx, ly, lz] of sockets) {
          const dx = lx * wall.sx * stretch;
          const dz = lz * wall.sz;
          const x = wall.x + c * dx + s * dz;
          const z = wall.y - s * dx + c * dz;
          const h = wall.elev + ly * wall.sy;
          const col = fixture === "blue" ? "58,192,255" : "255,162,62";
          // Push source slightly to the road-facing side of the wall so the wall's own front lens is not self-occluded,
          // while still strictly occluded from bleeding through the back of the wall.
          const src: LampPoint = { x: x + nx * 0.14, y: h, z: z + nz * 0.14 };
          pool(x + nx * 0.45, z + nz * 0.45 + Math.max(0, nz) * 0.35, 0.48 + 0.18 * wall.sx, 0.85 + h * 0.45, col, 0.34, 0, src, true);
        }
      }
      dirty = true;
    },
    /** Mounted glowing brand signs (art/world/gen/streetkit/sign_*.glb) cast bounded, wall-occluded ground pools. */
    lightSigns(sites: readonly Placement[], part: string) {
      const rgb = SIGN_GLOW_RGB[part];
      if (!rgb) return;
      const blade = part.startsWith("sign_blade_");
      for (const s of sites) {
        const nx = Math.sin(s.yaw);
        const nz = Math.cos(s.yaw);
        projectEmitter(
          s.x + nx * 0.16,
          s.elev + (blade ? 1.05 : 0.65) * s.sy,
          s.y + nz * 0.16,
          nx, nz,
          (blade ? 1.15 : 2.10) * s.sx,
          (blade ? 1.65 : 1.05) * s.sy,
          rgb,
          blade ? 0.66 : 0.72,
        );
        // Cross-alley facing wall signs & blades bounce warm/cyan light across the open wet alley mouth!
        if (Math.abs(nx) > 0.38) {
          const src: LampPoint = { x: s.x + nx * 1.25, y: s.elev + 1.35 * s.sy, z: s.y + nz * 1.25 };
          const col = rgb.join(",");
          pool(s.x + nx * 3.8, s.y + nz * 2.4 + 1.6, 2.85, 4.2, col, 0.56, 0, src, true);
        }
      }
      dirty = true;
    },
    /** Self-illuminated storefronts, streetlamps, vending machines, neon signboards, parked bikes, and bollard lamps. */
    lightSelfLit(sites: readonly Placement[], part: string) {
      if (part === "base_shop_bay") {
        for (const s of sites) {
          const c = Math.cos(s.yaw);
          const sn = Math.sin(s.yaw);
          const nx = sn;
          const nz = c;
          for (const lx of [-1.85, 0.0, 1.85]) {
            const wx = s.x + c * (lx * s.sx) + sn * (1.55 * s.sz);
            const wz = s.y - sn * (lx * s.sx) + c * (1.55 * s.sz);
            projectEmitter(wx, s.elev + 1.45 * s.sy, wz, nx, nz, 1.95 * s.sx, 1.75 * s.sy, [255, 168, 48], 0.92);
          }
        }
        dirty = true;
      } else if (part === "hero_bao_front") {
        for (const s of sites) {
          const c = Math.cos(s.yaw);
          const sn = Math.sin(s.yaw);
          const nx = sn;
          const nz = c;
          // Warm golden light spilling directly onto the wet sidewalk & curb lip in front of UNCLE BAO'S!
          pool(s.x + sn * 1.15, s.y + c * 1.15, 3.6 * s.sx, 1.45, "255,158,38", 0.96, 0, undefined, false);
          pool(s.x + sn * 1.85, s.y + c * 1.85, 3.4 * s.sx, 1.35, "255,148,34", 0.72, 0, undefined, false);
          for (const [lx, rgb] of [[-1.65, [255, 166, 44]], [0.0, [255, 148, 34]], [1.65, [255, 174, 52]]] as const) {
            const wx = s.x + c * (lx * s.sx) + sn * (1.25 * s.sz);
            const wz = s.y - sn * (lx * s.sx) + c * (1.25 * s.sz);
            projectEmitter(wx, s.elev + 1.35 * s.sy, wz, nx, nz, 2.05 * s.sx, 1.85 * s.sy, rgb, 1.05);
          }
        }
        dirty = true;
      } else if (part === "hero_sirene_front") {
        for (const s of sites) {
          const c = Math.cos(s.yaw);
          const sn = Math.sin(s.yaw);
          const nx = sn;
          const nz = c;
          // Warm champagne-gold & electric-cobalt light spilling directly onto the wet sidewalk & curb lip!
          pool(s.x - 0.6 + sn * 1.15, s.y + c * 1.15, 2.8 * s.sx, 1.45, "255,180,72", 0.92, 0, undefined, false);
          pool(s.x + 1.8 + sn * 1.15, s.y + c * 1.15, 2.2 * s.sx, 1.45, "36,196,255", 0.94, 0, undefined, false);
          // Left & center warm champagne lounge bays + right electric sapphire CREDENCE vitrine & SIRENE marquee
          for (const [lx, rgb] of [[-1.75, [255, 186, 86]], [0.05, [255, 178, 76]], [1.85, [34, 196, 255]]] as const) {
            const wx = s.x + c * (lx * s.sx) + sn * (1.25 * s.sz);
            const wz = s.y - sn * (lx * s.sx) + c * (1.25 * s.sz);
            projectEmitter(wx, s.elev + 1.40 * s.sy, wz, nx, nz, 2.05 * s.sx, 1.85 * s.sy, rgb, 1.05);
          }
        }
        dirty = true;
      } else if (part === "hero_overvolt_kiosk") {
        for (const s of sites) {
          const c = Math.cos(s.yaw);
          const sn = Math.sin(s.yaw);
          const nx = sn;
          const nz = c;
          const wx = s.x + sn * (1.05 * s.sz);
          const wz = s.y + c * (1.05 * s.sz);
          projectEmitter(wx, s.elev + 1.32 * s.sy, wz, nx, nz, 2.15 * s.sx, 1.65 * s.sy, [34, 212, 255], 1.02);
        }
        dirty = true;
      } else if (part === "hero_kestrel_holo") {
        for (const s of sites) {
          const c = Math.cos(s.yaw);
          const sn = Math.sin(s.yaw);
          const nx = sn;
          const nz = c;
          pool(s.x + sn * 1.10, s.y + c * 1.10, 2.4 * s.sx, 1.45, "36,196,255", 0.94, 0, undefined, false);
          const wx = s.x + sn * (1.15 * s.sz);
          const wz = s.y + c * (1.15 * s.sz);
          projectEmitter(wx, s.elev + 2.10 * s.sy, wz, nx, nz, 2.65 * s.sx, 2.85 * s.sy, [34, 196, 255], 1.08);
        }
        dirty = true;
      } else if (part === "hero_bao_annex") {
        for (const s of sites) {
          const c = Math.cos(s.yaw);
          const sn = Math.sin(s.yaw);
          const nx = sn;
          const nz = c;
          pool(s.x + sn * 1.10, s.y + c * 1.10, 2.6 * s.sx, 1.45, "255,114,34", 0.96, 0, undefined, false);
          const wx = s.x + sn * (1.15 * s.sz);
          const wz = s.y + c * (1.15 * s.sz);
          projectEmitter(wx, s.elev + 1.85 * s.sy, wz, nx, nz, 2.45 * s.sx, 2.45 * s.sy, [255, 118, 36], 1.06);
        }
        dirty = true;
      } else if (part in LATER_FRONT_GLOW) {
        // The four later two-storey fronts: window light on the wet ground before them, the middle bay in the
        // colour of the brand's sign.
        const sign = LATER_FRONT_GLOW[part];
        for (const s of sites) {
          const c = Math.cos(s.yaw);
          const sn = Math.sin(s.yaw);
          pool(s.x + sn * 1.15 * s.sz, s.y + c * 1.15 * s.sz, 3.4 * s.sx, 1.45, "255,166,58", 0.9, 0, undefined, false);
          for (const [lx, rgb] of [[-1.65, [255, 170, 60]], [0.0, sign], [1.65, [255, 170, 60]]] as const) {
            const wx = s.x + c * (lx * s.sx) + sn * (1.25 * s.sz);
            const wz = s.y - sn * (lx * s.sx) + c * (1.25 * s.sz);
            projectEmitter(wx, s.elev + 1.35 * s.sy, wz, sn, c, 2.05 * s.sx, 1.85 * s.sy, rgb, 1.0);
          }
        }
        dirty = true;
      } else if (part === "street_bollard_lamp") {
        for (const s of sites) {
          const nx = Math.sin(s.yaw);
          const nz = Math.cos(s.yaw);
          const rgb = bollardColorRgb(s.x, s.y);
          const col = rgb.join(",");
          // Warm halo right on the rail/curb beside each pillar bollard (illuminates guardrail bar & coping via EDGE_PBR)
          pool(s.x, s.y, 1.95, 1.15, col, 0.68, 0, undefined, false);
          // Offset source slightly past the curb lip into the street so the curb parapet beneath the bollard
          // does not self-occlude its own road/alley puddle while walls behind it still strictly occlude.
          const src: LampPoint = { x: s.x + nx * 0.72, y: s.elev + 1.24 * s.sy, z: s.y + nz * 0.72 };
          pool(s.x + nx * 1.45, s.y + nz * 1.45, 1.65, 1.85, col, 0.56, 0, src, true);
          projectEmitter(src.x, src.y, src.z, nx, nz, 0.78, 1.25, rgb, 0.58);
        }
        dirty = true;
      } else if (part === "street_lamp_neon") {
        for (const s of sites) {
          const nx = Math.sin(s.yaw);
          const nz = Math.cos(s.yaw);
          // Alternate electric cobalt-cyan and warm tungsten-amber reflection columns across lane curbs for rich warm/cool rhythm.
          const coolLamp = Math.abs(Math.round(s.x * 3 + s.y)) % 3 === 0;
          const mainRgb: readonly [number, number, number] = coolLamp ? [32, 198, 255] : [255, 148, 34];
          const mainStr = mainRgb.join(",");
          const src: LampPoint = { x: s.x + nx * 0.85, y: s.elev + 2.20 * s.sy, z: s.y + nz * 0.85 };
          pool(s.x + nx * 2.2, s.y + nz * 2.2, 1.75, 2.55, mainStr, 0.58, 0, src, true);
          projectEmitter(src.x, src.y, src.z, nx, nz, 1.05, 2.20, mainRgb, 0.78);
          pool(s.x + nx * 5.6, s.y + nz * 5.6, 1.35, 3.85, mainStr, 0.36, 0, src, true);
        }
        dirty = true;
      } else if (part === "vending_glow") {
        for (const s of sites) {
          const nx = Math.sin(s.yaw);
          const nz = Math.cos(s.yaw);
          const src: LampPoint = { x: s.x + nx * 0.88, y: s.elev + 1.42 * s.sy, z: s.y + nz * 0.88 };
          projectEmitter(src.x, src.y, src.z, nx, nz, 1.45 * s.sx, 1.75 * s.sy, [36, 206, 255], 0.92);
          pool(s.x + nx * 4.2, s.y + nz * 4.2, 1.85, 3.65, "36,204,255", 0.52, 0, src, true);
          pool(s.x + nx * 2.0, s.y + nz * 2.0, 1.55, 2.25, "86,164,255", 0.40, 0, src, true);
        }
        dirty = true;
      } else if (part === "neon_signboard") {
        for (const s of sites) {
          const nx = Math.sin(s.yaw);
          const nz = Math.cos(s.yaw);
          const src: LampPoint = { x: s.x + nx * 0.78, y: s.elev + 1.15 * s.sy, z: s.y + nz * 0.78 };
          projectEmitter(src.x, src.y, src.z, nx, nz, 1.40 * s.sx, 1.45 * s.sy, [42, 198, 255], 0.86);
          pool(s.x + nx * 3.6, s.y + nz * 3.6, 1.75, 3.25, "42,198,255", 0.46, 0, src, true);
          pool(s.x + nx * 1.8, s.y + nz * 1.8, 1.55, 2.05, "255,168,54", 0.38, 0, src, true);
        }
        dirty = true;
      } else if (part === "street_bike") {
        for (const s of sites) {
          const nx = Math.sin(s.yaw);
          const nz = Math.cos(s.yaw);
          const head: LampPoint = { x: s.x + nx * 0.95, y: s.elev + 0.72 * s.sy, z: s.y + nz * 0.95 };
          const tail: LampPoint = { x: s.x - nx * 0.95, y: s.elev + 0.76 * s.sy, z: s.y - nz * 0.95 };
          pool(head.x + nx * 1.05, head.z + nz * 1.05, 1.25, 1.45, "255,174,62", 0.46, 0, head, true);
          pool(tail.x - nx * 0.95, tail.z - nz * 0.95, 1.15, 1.35, "255,72,42", 0.44, 0, tail, true);
        }
        dirty = true;
      }
    },
    update(loadedKinds: ReadonlySet<string>, now: number, haveLanterns: boolean, haveGuides: boolean) {
      if (haveLanterns && !lanternsLit) {
        lightLanterns();
        lanternsLit = dirty = true;
      }
      if (haveGuides && !guidesLit) {
        for (const guide of guides) {
          const src: LampPoint = { x: guide.x, y: 0.35, z: guide.y };
          pool(guide.x, guide.y + 0.08, 0.48, 0.65, "255,186,74", 0.42, 0, src, true);
        }
        guidesLit = dirty = true;
      }
      if (waiting.size) {
        for (const [kind, sites] of waiting) {
          if (loadedKinds.has(kind)) {
            queue.push(...sites);
            waiting.delete(kind);
          }
        }
      }
      for (let i = 0; i < 16 && queue.length; i++) {
        illuminate(queue.pop()!);
        dirty = true;
      }
      if (dirty && (now - lastUpload > 220 || !queue.length)) {
        compressOutput();
        texture.needsUpdate = true;
        lastUpload = now;
        dirty = false;
      }
    },
  };
}

/**
 * Playable-build calm reflection map for Backstreet's wide lane and side alleys:
 * - Main lane: strictly source-tied warm-amber and icy-blue streaks directly below visible north-curb lamps,
 *   vending machines, glowing signs, lanterns, and fixtures, deduplicated so amber and cyan never stack into
 *   chartreuse/powdery curtains, with smooth Gaussian radial tapers and organic reach variation (zero flat
 *   horizontal cut-offs, zero streaks without a visible light source above them).
 * - South curb: gentle northward wet bounce beneath visible glowing south streetlamps.
 * - Side alleys (SERVICE 01 / 02): cohesive warm amber (BAO / CREDENCE / warm fixtures) and calm cyan-blue
 *   (SIRENE / OVERVOLT / cool fixtures) pools across the continuous wet pavers with zero hard-edged blobs.
 */
export function buildLaneReflections(
  width: number,
  height: number,
  fixtures: ReadonlyMap<Placement, Fixture>,
  buildings: readonly BuildingPlace[],
  lanterns: readonly LampSite[],
  streetProps: readonly Placement[] = [],
  cover: readonly { x: number; y: number; w: number; h: number }[] = [],
): THREE.CanvasTexture {
  const ppm = 12;
  const cw = Math.round(width * ppm);
  const ch = Math.round(height * ppm);
  // Accumulate per-emitter via smooth screen/max-safe blending on a Float32 RGB buffer so adjacent warm-amber and
  // icy-blue lights never add linearly into powdery yellow-green/chartreuse or clip into flat bright blocks.
  const buf = new Float32Array(cw * ch * 3);

  function addGaussian(
    cx: number,
    cz: number,
    rx: number,
    rz: number,
    r: number,
    gr: number,
    b: number,
    strength: number,
  ): void {
    const x0 = Math.max(0, Math.floor((cx - rx * 1.45) * ppm));
    const x1 = Math.min(cw - 1, Math.ceil((cx + rx * 1.45) * ppm));
    const z0 = Math.max(0, Math.floor((cz - rz * 1.45) * ppm));
    const z1 = Math.min(ch - 1, Math.ceil((cz + rz * 1.45) * ppm));
    const invRx2 = 1 / Math.max(0.04, rx * rx);
    const invRz2 = 1 / Math.max(0.04, rz * rz);
    const rr = (r / 255) * strength;
    const gg = (gr / 255) * strength;
    const bb = (b / 255) * strength;
    for (let pz = z0; pz <= z1; pz++) {
      const dz = (pz + 0.5) / ppm - cz;
      const dz2 = dz * dz * invRz2;
      if (dz2 > 2.2) continue;
      const rowOff = pz * cw * 3;
      for (let px = x0; px <= x1; px++) {
        const dx = (px + 0.5) / ppm - cx;
        const d2 = dx * dx * invRx2 + dz2;
        if (d2 > 2.2) continue;
        // Smooth Gaussian lobe tapering seamlessly to 0 with no hard outer boundary or flat cutoff.
        const w = Math.exp(-d2 * 2.15) * Math.max(0, 1 - d2 / 2.2);
        const sr = rr * w, sg = gg * w, sb = bb * w;
        const k = rowOff + px * 3;
        // Soft screen blend per channel prevents over-bright stacking while keeping transitions silky.
        const cr = buf[k], cg = buf[k + 1], cb = buf[k + 2];
        const nr = Math.max(cr, sr) + Math.min(cr, sr) * 0.22;
        const ng = Math.max(cg, sg) + Math.min(cg, sg) * 0.22;
        const nb = Math.max(cb, sb) + Math.min(cb, sb) * 0.22;
        buf[k] = nr;
        buf[k + 1] = ng;
        buf[k + 2] = nb;
      }
    }
  }

  const AMBER: readonly [number, number, number] = [255, 160, 74];
  const COOL: readonly [number, number, number] = [56, 148, 255];
  const SOFT_VIOLET: readonly [number, number, number] = [104, 144, 255];

  interface LaneSource {
    x: number;
    z: number;
    rgb: readonly [number, number, number];
    priority: number;
    strength: number;
    width: number;
    reach: number;
  }

  // 1. Main road north-curb emitters (x inside the playable corridor [38..width-38], strictly visible props/signs/lamps).
  const northCandidates: LaneSource[] = [];
  const inLaneX = (x: number): boolean => x >= 38 && x <= width - 38;
  const hash01 = (x: number): number => Math.abs(Math.sin(x * 12.9898) * 43758.5453) % 1;

  for (const s of streetProps) {
    if (!inLaneX(s.x) || s.y < 30.2 || s.y > 33.4) continue;
    const h = hash01(s.x);
    if (s.part === "street_lamp_neon") {
      northCandidates.push({ x: s.x, z: s.y, rgb: AMBER, priority: 4, strength: 0.72, width: 0.74, reach: 4.8 + h * 1.4 });
    } else if (s.part === "vending_glow") {
      northCandidates.push({ x: s.x, z: s.y, rgb: COOL, priority: 4, strength: 0.68, width: 0.78, reach: 4.4 + h * 1.3 });
    } else if (s.part === "sign_kestrel" || s.part === "sign_sirene" || s.part === "sign_overvolt" || s.part === "sign_blade_sirene") {
      northCandidates.push({ x: s.x, z: s.y, rgb: COOL, priority: 3, strength: 0.64, width: 0.80, reach: 4.3 + h * 1.4 });
    } else if (s.part === "sign_bao" || s.part === "sign_credence" || s.part === "sign_gloss" || s.part === "sign_blade_bao") {
      northCandidates.push({ x: s.x, z: s.y, rgb: AMBER, priority: 3, strength: 0.66, width: 0.78, reach: 4.5 + h * 1.4 });
    } else if (s.part === "sign_opaline" || s.part === "sign_blade_opaline" || s.part === "neon_signboard" || s.part === "sign_meridian") {
      northCandidates.push({ x: s.x, z: s.y, rgb: SOFT_VIOLET, priority: 2, strength: 0.56, width: 0.74, reach: 4.0 + h * 1.3 });
    }
  }
  for (const l of lanterns) {
    if (!inLaneX(l.x) || l.y < 29.8 || l.y > 33.4) continue;
    const h = hash01(l.x + 3.1);
    northCandidates.push({
      x: l.x, z: l.y, rgb: l.amber ? AMBER : COOL, priority: 3, strength: 0.68, width: 0.74, reach: 4.6 + h * 1.5,
    });
  }
  for (const [wall, fixture] of fixtures) {
    if (!inLaneX(wall.x) || wall.y < 29.5 || wall.y > 34.0) continue;
    const h = hash01(wall.x + 7.7);
    northCandidates.push({
      x: wall.x, z: wall.y, rgb: fixture === "blue" ? COOL : AMBER, priority: 2, strength: 0.60, width: 0.68, reach: 4.0 + h * 1.4,
    });
  }

  // Deduplicate along X so closely spaced opposite-hue props never stack into yellow-green curtains,
  // keeping foreground curb lamps/vending machines strictly matched to the road streak beneath them.
  northCandidates.sort((a, b) => b.priority - a.priority || a.x - b.x);
  const keptNorth: LaneSource[] = [];
  for (const src of northCandidates) {
    if (keptNorth.some(k => Math.abs(k.x - src.x) < 3.4)) continue;
    keptNorth.push(src);
  }

  const northHedges = cover.filter(c => c.y < 36 && c.y > 28);
  for (const src of keptNorth) {
    const hedge = northHedges.find(c => Math.abs(src.x - c.x) < c.w * 0.48);
    // Behind dense stealth hedges, tall visible glowing signs cast a soft, attenuated sheen past the hedge lip.
    const atten = hedge ? 0.84 : 1.08;
    const startZ = hedge ? Math.max(src.z, hedge.y + hedge.h * 0.5 - 0.55) : Math.max(src.z, 31.8);
    const [r, gr, b] = src.rgb;
    const st = src.strength * atten;
    // Near-curb soft head + organically tapered vertical tail (smooth Gaussian falloff, zero flat cutoff).
    addGaussian(src.x, startZ + 1.15, src.width * 0.84, 2.05, r, gr, b, st * 0.94);
    addGaussian(src.x, startZ + 1.40 + src.reach * 0.42, src.width * 1.08, src.reach * 0.74, r, gr, b, st * 0.68);
    addGaussian(src.x, startZ + 1.95 + src.reach * 0.78, src.width * 1.34, src.reach * 0.90, r, gr, b, st * 0.26);
  }

  // 2. Main road south-curb glowing lamps: subtle grounded northward wet shoulder bounce beneath visible lamps.
  const southCandidates: LaneSource[] = [];
  for (const s of streetProps) {
    if (!inLaneX(s.x) || s.y < 51.0 || s.y > 53.6) continue;
    if (s.part === "street_lamp_neon") {
      southCandidates.push({ x: s.x, z: s.y, rgb: AMBER, priority: 3, strength: 0.54, width: 0.85, reach: 2.8 });
    } else if (s.part === "vending_glow") {
      southCandidates.push({ x: s.x, z: s.y, rgb: COOL, priority: 2, strength: 0.46, width: 0.80, reach: 2.5 });
    }
  }
  for (const l of lanterns) {
    if (!inLaneX(l.x) || l.y < 50.5 || l.y > 53.8) continue;
    southCandidates.push({ x: l.x, z: l.y, rgb: l.amber ? AMBER : COOL, priority: 2, strength: 0.48, width: 0.80, reach: 2.6 });
  }
  southCandidates.sort((a, b) => b.priority - a.priority || a.x - b.x);
  const keptSouth: LaneSource[] = [];
  for (const src of southCandidates) {
    if (keptSouth.some(k => Math.abs(k.x - src.x) < 4.0)) continue;
    keptSouth.push(src);
    const [r, gr, b] = src.rgb;
    addGaussian(src.x, src.z - 1.35, src.width, src.reach * 0.62, r, gr, b, src.strength * 0.85);
    addGaussian(src.x, src.z - 2.35, src.width * 1.25, src.reach * 0.88, r, gr, b, src.strength * 0.42);
  }

  // 3. Backstreet side alleys (north alleys y < 32 and south alleys y > 52):
  // cohesive warm amber (BAO lanterns, warm shopfronts, amber fixtures) + cool cyan-blue (SIRENE/OVERVOLT/blue fixtures)
  // across the continuous wet pavers with zero hard-edged paint-spill cutouts.
  for (const [wall, fixture] of fixtures) {
    if (wall.y >= 31.5 && wall.y <= 52.5) continue;
    const [r, gr, b] = fixture === "blue" ? COOL : AMBER;
    const nx = Math.sin(wall.yaw);
    const nz = Math.cos(wall.yaw);
    addGaussian(wall.x + nx * 0.75, wall.y + nz * 0.75 + 0.45, 0.95, 2.25, r, gr, b, 0.48);
    addGaussian(wall.x + nx * 1.35, wall.y + nz * 1.35 + 1.15, 1.35, 3.10, r, gr, b, 0.24);
  }
  const propKinds = new Set(["vehicle", "planter", "planter-hazel", "planter-rain", "bench", "booth", "stand", "kiosk"]);
  for (const shop of buildings) {
    if (propKinds.has(shop.kind) || shop.bottom < 0) continue;
    if (shop.y >= 31.0 && shop.y <= 53.0) continue;
    const cool = shop.kind.startsWith("kestrel") || shop.kind.startsWith("spotless")
      || shop.kind.startsWith("longwave") || shop.kind.startsWith("overvolt");
    const warm = shop.kind.startsWith("bao") || shop.kind.startsWith("credence") || shop.kind.startsWith("canteen");
    const [r, gr, b] = cool ? COOL : AMBER;
    const power = warm ? 0.54 : cool ? 0.46 : 0.36;
    const nx = Math.sin(shop.yaw);
    const nz = Math.cos(shop.yaw);
    const [fx, fz] = bayPoint(shop, 0, shop.depth * 0.5);
    addGaussian(fx + nx * 1.35, fz + nz * 1.15 + 0.55, 1.65, 2.55, r, gr, b, power);
    addGaussian(fx + nx * 2.20, fz + nz * 1.85 + 1.35, 2.10, 3.40, r, gr, b, power * 0.44);
  }
  for (const s of streetProps) {
    if (s.y >= 31.2 && s.y <= 52.8) continue;
    if (!inLaneX(s.x)) continue;
    const nx = Math.sin(s.yaw);
    const nz = Math.cos(s.yaw);
    if (s.part === "sign_sirene" || s.part === "sign_overvolt" || s.part === "sign_blade_sirene") {
      addGaussian(s.x + nx * 1.4, s.y + nz * 1.2 + 0.6, 1.45, 2.40, COOL[0], COOL[1], COOL[2], 0.48);
    } else if (s.part === "sign_bao" || s.part === "sign_credence" || s.part === "sign_blade_bao") {
      addGaussian(s.x + nx * 1.4, s.y + nz * 1.2 + 0.6, 1.55, 2.50, AMBER[0], AMBER[1], AMBER[2], 0.52);
    } else if (s.part === "street_bollard_lamp") {
      // Keep alley bollards warm-amber on the west BAO side and cool-blue on the east SIRENE/OVERVOLT side
      // so no detached hot-magenta paint splash appears over SERVICE 01.
      const eastSide = (s.x > 79 && s.x < 90) || (s.x > 161 && s.x < 172);
      const [r, gr, b] = eastSide ? COOL : AMBER;
      addGaussian(s.x + nx * 0.95, s.y + nz * 0.95 + 0.35, 1.10, 1.85, r, gr, b, 0.38);
    }
  }
  for (const l of lanterns) {
    if (l.y >= 31.2 && l.y <= 52.8) continue;
    if (!inLaneX(l.x)) continue;
    const [r, gr, b] = l.amber ? AMBER : COOL;
    addGaussian(l.x, l.y + 0.85, 1.25, 2.15, r, gr, b, 0.48);
  }

  const g = canvasBrush(cw, ch);
  const img = g.createImageData(cw, ch);
  const d = img.data;
  for (let i = 0, j = 0; i < buf.length; i += 3, j += 4) {
    let r = buf[i], gr = buf[i + 1], b = buf[i + 2];
    const pk = r > gr ? (r > b ? r : b) : (gr > b ? gr : b);
    if (pk > 0.78) {
      // Hue-preserving soft roll-off keeps peak streaks silky without desaturating into white/yellow.
      const target = 0.78 + (pk - 0.78) / (1 + (pk - 0.78) * 3.2) * 0.16;
      const k = target / pk;
      r *= k; gr *= k; b *= k;
    }
    d[j] = Math.min(255, Math.round(r * 255));
    d[j + 1] = Math.min(255, Math.round(gr * 255));
    d[j + 2] = Math.min(255, Math.round(b * 255));
    d[j + 3] = 255;
  }
  g.putImageData(img, 0, 0);
  const tex = new THREE.CanvasTexture(g.canvas);
  tex.flipY = false;
  return tex;
}
