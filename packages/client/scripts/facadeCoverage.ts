// Computes exact geometric screen-space coverage (building facade vs walkable ground vs bare roof vs open horizon)
// for every target camera on District and Backstreet by ray-casting the real 3D camera frustum against the planned
// building envelopes, kit walls, and walkable distance field.
import { writeFileSync } from "node:fs";
import * as THREE from "three";
import type { MapData } from "@cyberlane/sim";
import district from "../../../content/maps/district.json" with { type: "json" };
import backstreet from "../../../content/maps/backstreet.json" with { type: "json" };
import kitTable from "../../../art/world/world_table.json" with { type: "json" };
import { CAMERA } from "../src/game/camera.ts";
import { planWorld, sampleField, ROOF_Y, type KitDims } from "../src/game/worldPlan.ts";
import { shopPlan } from "../src/game/world/shopPlan.ts";
import { buildingPlaces, type BuildingPlace } from "../src/game/world/buildings/layout.ts";
import { lowerCityPlaces } from "../src/game/world/buildings/lowerCity.ts";
import { streetSignPlacements } from "../src/game/world/streetSigns.ts";

const kit = Object.fromEntries(Object.entries(kitTable).filter(([k]) => k !== "_doc")) as unknown as Record<string, KitDims>;

const HUD_BOXES = [
  [0.315, 0.0, 0.685, 0.115],
  [0.858, 0.0, 1.0, 0.08],
  [0.0, 0.785, 0.235, 1.0],
  [0.268, 0.875, 0.732, 1.0],
  [0.815, 0.755, 1.0, 1.0],
  [0.4, 0.825, 0.6, 0.88],
] as const;

interface BoxObj {
  cx: number; cy: number; cz: number;
  hx: number; hy: number; hz: number;
  cos: number; sin: number;
  isFacade: boolean;
}

function makeBoxes(places: BuildingPlace[]): BoxObj[] {
  const furniture = new Set(["planter", "planter-hazel", "planter-rain", "bench", "vehicle", "market-hauler"]);
  return places.map(p => ({
    cx: p.x,
    cy: p.bottom + p.height / 2,
    cz: p.y,
    hx: p.width / 2,
    hy: p.height / 2,
    hz: p.depth / 2,
    cos: Math.cos(-p.yaw),
    sin: Math.sin(-p.yaw),
    isFacade: !furniture.has(p.kind),
  }));
}

function rayObb(ox: number, oy: number, oz: number, dx: number, dy: number, dz: number, b: BoxObj): { t: number; hitTop: boolean } | null {
  const rx = ox - b.cx, ry = oy - b.cy, rz = oz - b.cz;
  const lox = rx * b.cos + rz * b.sin;
  const loy = ry;
  const loz = -rx * b.sin + rz * b.cos;
  const ldx = dx * b.cos + dz * b.sin;
  const ldy = dy;
  const ldz = -dx * b.sin + dz * b.cos;

  let tmin = 0.01, tmax = 1e6;
  let hitAxis = -1;
  const axes: [number, number, number, number][] = [
    [lox, ldx, b.hx, 0],
    [loy, ldy, b.hy, 1],
    [loz, ldz, b.hz, 2],
  ];
  for (const [o, d, h, ax] of axes) {
    if (Math.abs(d) < 1e-8) {
      if (Math.abs(o) > h) return null;
      continue;
    }
    let t1 = (-h - o) / d;
    let t2 = (h - o) / d;
    if (t1 > t2) { const tmp = t1; t1 = t2; t2 = tmp; }
    if (t1 > tmin) { tmin = t1; hitAxis = ax; }
    if (t2 < tmax) tmax = t2;
    if (tmin > tmax) return null;
  }
  return { t: tmin, hitTop: hitAxis === 1 };
}

function measureCamera(map: MapData, fx: number, fz: number, pitchDeg = CAMERA.pitch, fov = CAMERA.fov, dist = CAMERA.zoomDefault) {
  const plan = planWorld(map, { kit });
  const upper = buildingPlaces(map, plan, kit, shopPlan(map, plan, kit));
  const lower = lowerCityPlaces(map, upper);
  const signs = streetSignPlacements(map, kit, upper, lower);
  const kitBuildings: BuildingPlace[] = signs
    .filter(p => p.part === "base_shop_bay" || p.part.startsWith("skyline_tower_"))
    .map(p => {
      const d = kit[p.part].dims;
      return {
        x: p.x, y: p.y, yaw: p.yaw, bottom: p.elev, kind: "credence" as const,
        width: d[0] * p.sx, depth: d[2] * p.sz, height: d[1] * p.sy,
      };
    });
  const allBuildings = [...upper, ...lower, ...kitBuildings];
  const boxes = makeBoxes(allBuildings);
  const inOverlook = (rx: number, rz: number): boolean => {
    for (const b of map.bases) {
      const side = b.team === "A" ? -1 : 1;
      const dx = rx - b.x, dz = rz - b.y;
      const r = Math.hypot(dx, dz);
      if (r <= b.r + 0.45 || r > b.r + 24) continue;
      const ang = Math.atan2(dx * side, -dz);
      if ((ang > 0.65 && ang < 0.89) || (ang > 1.15 && ang < 1.60)) return true;
    }
    return false;
  };

  const aspect = 1600 / 900;
  const cam = new THREE.PerspectiveCamera(fov, aspect, 1, 400);
  const pitch = (pitchDeg * Math.PI) / 180;
  cam.position.set(fx, Math.sin(pitch) * dist, fz + Math.cos(pitch) * dist);
  cam.lookAt(fx, 0, fz);
  cam.updateMatrixWorld();
  cam.updateProjectionMatrix();

  const W = 200, H = 112;
  const raycaster = new THREE.Raycaster();
  const ndc = new THREE.Vector2();

  const buckets = {
    top: { facade: 0, roof: 0, ground: 0, sky: 0, total: 0 },
    road: { facade: 0, roof: 0, ground: 0, sky: 0, total: 0 },
    near: { facade: 0, roof: 0, ground: 0, sky: 0, total: 0 },
    all: { facade: 0, roof: 0, ground: 0, sky: 0, total: 0 },
  };

  for (let py = 0; py < H; py++) {
    const sy = (py + 0.5) / H;
    const reg = sy < 0.33 ? "top" : sy < 0.78 ? "road" : "near";
    for (let px = 0; px < W; px++) {
      const sx = (px + 0.5) / W;
      if (HUD_BOXES.some(([x0, y0, x1, y1]) => sx >= x0 && sx <= x1 && sy >= y0 && sy <= y1)) continue;
      ndc.set(sx * 2 - 1, 1 - sy * 2);
      raycaster.setFromCamera(ndc, cam);
      const o = raycaster.ray.origin;
      const d = raycaster.ray.direction;

      // Ground plane y = 0 and roof plane y = ROOF_Y
      let bestT = Infinity;
      let kind: "facade" | "roof" | "ground" | "sky" = "sky";

      if (d.y < -1e-5) {
        const tGround = -o.y / d.y;
        const gx = o.x + d.x * tGround;
        const gz = o.z + d.z * tGround;
        if (gx >= 0 && gx <= map.width && gz >= 0 && gz <= map.height) {
          const sd = sampleField(plan.walk, gx, gz);
          if (sd <= 0.1) {
            bestT = tGround;
            kind = "ground";
          }
        }
        const tRoof = (ROOF_Y - o.y) / d.y;
        const rx = o.x + d.x * tRoof;
        const rz = o.z + d.z * tRoof;
        if (tRoof < bestT && rx >= 0 && rx <= map.width && rz >= 0 && rz <= map.height && !inOverlook(rx, rz)) {
          const sd = sampleField(plan.walk, rx, rz);
          if (sd > 0.1) {
            bestT = tRoof;
            kind = "roof";
          }
        }
      }

      for (const b of boxes) {
        const hit = rayObb(o.x, o.y, o.z, d.x, d.y, d.z, b);
        if (hit && hit.t < bestT) {
          bestT = hit.t;
          kind = b.isFacade && !hit.hitTop ? "facade" : "roof";
        }
      }

      buckets[reg][kind]++;
      buckets[reg].total++;
      buckets.all[kind]++;
      buckets.all.total++;
    }
  }

  const pct = (b: typeof buckets.all) => ({
    facade_pct: Number(((b.facade / Math.max(1, b.total)) * 100).toFixed(1)),
    ground_pct: Number(((b.ground / Math.max(1, b.total)) * 100).toFixed(1)),
    roof_pct: Number(((b.roof / Math.max(1, b.total)) * 100).toFixed(1)),
    sky_pct: Number(((b.sky / Math.max(1, b.total)) * 100).toFixed(1)),
  });
  return { top: pct(buckets.top), road: pct(buckets.road), near: pct(buckets.near), all: pct(buckets.all) };
}

const dMap = district as unknown as MapData;
const bMap = backstreet as unknown as MapData;

const cameras: Record<string, [MapData, number, number]> = {
  "district-base": [dMap, 19, 70.5],
  "district-lane": [dMap, 92, 27.7],
  "district-lane-b": [dMap, 153.5, 124.8],
  "district-fight": [dMap, 120, 125.5],
  "district-camp": [dMap, 73.5, 61.0],
  "backstreet-base": [bMap, 18, 39.0],
  "backstreet-lane": [bMap, 105, 43.0],
  "backstreet-fight": [bMap, 120, 42.5],
  "backstreet-alley": [bMap, 79, 25.0],
};

const pitchArg = process.env.CAM_PITCH ? Number(process.env.CAM_PITCH) : CAMERA.pitch;
const fovArg = process.env.CAM_FOV ? Number(process.env.CAM_FOV) : CAMERA.fov;
const distArg = process.env.CAM_DIST ? Number(process.env.CAM_DIST) : CAMERA.zoomDefault;
const out: Record<string, ReturnType<typeof measureCamera>> = {};
for (const [name, [m, x, z]] of Object.entries(cameras)) {
  out[name] = measureCamera(m, x, z, pitchArg, fovArg, distArg);
}

const dest = process.argv[2];
if (dest) writeFileSync(dest, JSON.stringify(out, null, 2) + "\n");
else console.log(JSON.stringify(out, null, 2));
