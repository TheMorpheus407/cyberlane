import type { MapData } from "@cyberlane/protocol";
import type { KitDims, Placement } from "./placements.ts";
import type { BuildingPlace } from "./buildings/layout.ts";

interface Segment { ax: number; az: number; dx: number; dz: number; height: number; open: boolean }
export interface LampPoint { x:number; y:number; z:number }
export type Shadow = readonly [number,number,number,number,number,number,number,number];

export interface ScreenQuery {
  (lamp: LampPoint, x: number, z: number, reach: number, fullSolid?: boolean): Shadow[];
  blocked(ax: number, az: number, bx: number, bz: number): boolean;
}

function segmentsIntersect(ax: number, az: number, bx: number, bz: number, cx: number, cz: number, dx: number, dz: number): boolean {
  const rx = bx - ax, rz = bz - az;
  const denom = rx * dz - rz * dx;
  if (Math.abs(denom) < 1e-7) return false;
  const qpx = cx - ax, qpz = cz - az;
  const t = (qpx * dz - qpz * dx) / denom;
  const u = (qpx * rz - qpz * rx) / denom;
  return t > 0.03 && t < 0.99 && u >= -0.02 && u <= 1.02;
}

/** Cast from each measured window or sign to its virtual image on the wet street, occluded by all solid walls and buildings. */
export function lightScreens(
  placements: Placement[],
  dimensions: Record<string, KitDims>,
  buildings: readonly BuildingPlace[] = [],
  cover: readonly MapData["cover"][number][] = [],
): ScreenQuery {
  const cells = new Map<string, Segment[]>();
  const cell = (x: number) => Math.floor(x / 8);

  function addSegment(screen: Segment): void {
    const x0 = Math.min(screen.ax, screen.ax + screen.dx);
    const x1 = Math.max(screen.ax, screen.ax + screen.dx);
    const z0 = Math.min(screen.az, screen.az + screen.dz);
    const z1 = Math.max(screen.az, screen.az + screen.dz);
    for (let z = cell(z0); z <= cell(z1); z++) {
      for (let x = cell(x0); x <= cell(x1); x++) {
        const key = x + "," + z;
        const list = cells.get(key);
        if (list) list.push(screen);
        else cells.set(key, [screen]);
      }
    }
  }

  for (const p of placements) {
    if (p.layer !== "wall") continue;
    const bounds = dimensions[p.part];
    if (!bounds) continue;
    const open = p.part === "service_fence_2m" || p.part === "frontage_rail_4m";
    const height = p.elev + bounds.bbox_max[1] * p.sy;
    if (p.part.startsWith("wall_corner") || p.part === "wall_end") {
      // Corner blocks and end caps close miter seams so light never leaks through wall joints.
      const w = (bounds.bbox_max[0] - bounds.bbox_min[0]) * p.sx * 0.52;
      const d = (bounds.bbox_max[2] - bounds.bbox_min[2]) * p.sz * 0.52;
      const c = Math.cos(p.yaw), s = Math.sin(p.yaw);
      addSegment({ ax: p.x - c * w, az: p.y + s * w, dx: c * 2 * w, dz: -s * 2 * w, height, open: false });
      addSegment({ ax: p.x - s * d, az: p.y - c * d, dx: s * 2 * d, dz: c * 2 * d, height, open: false });
      continue;
    }
    const length = (bounds.bbox_max[0] - bounds.bbox_min[0]) * p.sx;
    const dx = Math.cos(p.yaw) * length, dz = -Math.sin(p.yaw) * length;
    const ax = p.x - dx / 2, az = p.y - dz / 2;
    addSegment({ ax, az, dx, dz, height, open });
  }

  // Solid building shells occlude light from shops or alleys standing behind them.
  for (const b of buildings) {
    if (b.bottom < 0 || b.height < 1.6) continue;
    if (["planter", "planter-hazel", "planter-rain", "bench", "vehicle", "market-hauler"].includes(b.kind)) continue;
    const c = Math.cos(b.yaw), s = Math.sin(b.yaw);
    const hw = b.width * 0.48, hd = b.depth * 0.48;
    const corners: [number, number][] = [
      [b.x + c * -hw + s * -hd, b.y - s * -hw + c * -hd],
      [b.x + c *  hw + s * -hd, b.y - s *  hw + c * -hd],
      [b.x + c *  hw + s *  hd, b.y - s *  hw + c *  hd],
      [b.x + c * -hw + s *  hd, b.y - s * -hw + c *  hd],
    ];
    const h = b.bottom + b.height;
    for (let i = 0; i < 4; i++) {
      const [ax, az] = corners[i];
      const [bx, bz] = corners[(i + 1) % 4];
      addSegment({ ax, az, dx: bx - ax, dz: bz - az, height: h, open: false });
    }
  }

  // Dense stealth hedge beds also block exterior storefront glare from pouring straight through hedges onto Backstreet lane.
  for (const c of cover) {
    const hw = c.w * 0.48, hd = c.h * 0.48;
    const corners: [number, number][] = [
      [c.x - hw, c.y - hd],
      [c.x + hw, c.y - hd],
      [c.x + hw, c.y + hd],
      [c.x - hw, c.y + hd],
    ];
    for (let i = 0; i < 4; i++) {
      const [ax, az] = corners[i];
      const [bx, bz] = corners[(i + 1) % 4];
      addSegment({ ax, az, dx: bx - ax, dz: bz - az, height: 1.65, open: false });
    }
  }

  const query = ((lamp: LampPoint, x: number, z: number, reach: number, fullSolid = false): Shadow[] => {
    const nearby = new Set<Segment>();
    for (let j = cell(Math.min(lamp.z, z - reach)); j <= cell(Math.max(lamp.z, z + reach)); j++) {
      for (let i = cell(Math.min(lamp.x, x - reach)); i <= cell(Math.max(lamp.x, x + reach)); i++) {
        for (const w of cells.get(i + "," + j) ?? []) nearby.add(w);
      }
    }
    const shadows: Shadow[] = [];
    for (const w of nearby) {
      const ax = w.ax - lamp.x, az = w.az - lamp.z, bx = ax + w.dx, bz = az + w.dz;
      function band(low: number, high: number): void {
        if (low >= lamp.y) return;
        const near = lamp.y / (lamp.y - low);
        const far = lamp.y / Math.max(0.0001, lamp.y - high);
        shadows.push([
          lamp.x + ax * near, lamp.z + az * near,
          lamp.x + bx * near, lamp.z + bz * near,
          lamp.x + bx * far, lamp.z + bz * far,
          lamp.x + ax * far, lamp.z + az * far,
        ]);
      }
      if (w.open) {
        band(0, w.height * 0.44);
        band(w.height * 0.88, w.height);
      } else {
        // In fullSolid mode (reflections on enclosed courts/streets), opaque barriers block all ground spill behind them.
        const opaqueTop = fullSolid ? Math.max(w.height * 1.35, lamp.y) : w.height;
        band(0, opaqueTop);
      }
    }
    return shadows;
  }) as ScreenQuery;

  query.blocked = (ax: number, az: number, bx: number, bz: number): boolean => {
    const x0 = Math.min(ax, bx), x1 = Math.max(ax, bx);
    const z0 = Math.min(az, bz), z1 = Math.max(az, bz);
    for (let j = cell(z0); j <= cell(z1); j++) {
      for (let i = cell(x0); i <= cell(x1); i++) {
        for (const w of cells.get(i + "," + j) ?? []) {
          if (w.open) continue;
          if (segmentsIntersect(ax, az, bx, bz, w.ax, w.az, w.dx, w.dz)) return true;
        }
      }
    }
    return false;
  };

  return query;
}
