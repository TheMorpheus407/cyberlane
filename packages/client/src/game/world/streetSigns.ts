import type { MapData } from "@cyberlane/protocol";
import type { BuildingPlace } from "./buildings/layout.ts";
import { ROOF_Y } from "./fields.ts";
import type { LampSite } from "./lampSites.ts";
import { place, type KitDims, type Placement } from "./placements.ts";
import { bayPoint } from "./shopPlan.ts";
import { clearStreetPieces } from "./streetClearance.ts";
import { kitVolume, occupiedCells, sceneryGrid } from "./solidFootprints.ts";
import { inOverlook, overlookNorth, southOverlook } from "./overlook.ts";
import { openDrop, overDrop } from "./drawnGround.ts";

// Buildings that already display an iconic open shopfront or crisp branded fascia on their ground floor —
// never hang a horizontal sign across their open doorways, counters, or baked brand header (pair with corner blades instead).
/** Scale of the neon street lamp against its surveyed envelope. */
const LAMP_HEIGHT = 1.3;

const SELF_BRANDED = new Set([
  "spotless", "holdfast", "charge", "service-row", "credence", "credence-gallery", "credence-bourse",
  "kestrel", "kestrel-garage", "bao", "bao-corner", "overvolt", "longwave",
]);

/**
 * Place illuminated base SHOP bays, layered cyberpunk skyline towers beyond each base railing,
 * glowing neon brand signs at match-camera sightline height, and warm curb bollard lanterns across
 * both District and Backstreet (lanes, alleys, camp entries, and base terraces).
 * Every part is strictly verified against the core's walkable navigation grid and kept clear of
 * neighbouring lanterns, benches, planters, booths, and barrier walls so no two props collide or clip.
 */
export function streetSignPlacements(
  map: MapData,
  kit: Record<string, KitDims>,
  buildings: readonly BuildingPlace[],
  lowerCity: readonly BuildingPlace[],
  lanterns: readonly LampSite[] = [],
  walls: readonly Placement[] = [],
): Placement[] {
  const grid = sceneryGrid(map);
  const overlook = southOverlook(map);
  const open = openDrop(map);
  const out: Placement[] = [];
  const has = (part: string): boolean => part in kit;
  const pick = (...candidates: string[]): string | null => candidates.find(has) ?? null;

  const isGroundFixture = (part: string): boolean =>
    part === "street_lamp_neon" || part === "street_bollard_lamp" || part === "vending_glow"
    || part === "neon_signboard" || part === "street_bike" || part === "roof_ac" || part === "roof_vent";

  const solidWalls = walls.filter(w => w.layer === "wall");

  function clearOfFurnitureAndLanterns(p: Placement, dims: KitDims): boolean {
    if (!isGroundFixture(p.part)) return true;
    const hw = dims.dims[0] * p.sx * 0.40;
    const hd = dims.dims[2] * p.sz * 0.34;
    const rad = Math.max(hw, hd);
    // Never collide with Victorian quay lanterns (lampSites).
    for (const l of lanterns) {
      if (Math.hypot(l.x - p.x, l.y - p.y) < rad + 1.25) return false;
    }
    // Never collide with placed buildings, benches, planters, booths, or vehicles.
    for (const b of buildings) {
      if (b.bottom < 0) continue;
      const dx = p.x - b.x, dz = p.y - b.y;
      const c = Math.cos(b.yaw), s = Math.sin(b.yaw);
      const localX = Math.abs(dx * c - dz * s);
      const localZ = Math.abs(dx * s + dz * c);
      if (localX < b.width * 0.5 + hw + 0.08 && localZ < b.depth * 0.5 + hd + 0.06) return false;
    }
    // Keep street fixtures clear of the front masonry/rail body of solid barriers so bollards never clip guardrails,
    // while allowing curb fixtures to stand cleanly on the sidewalk deck just behind open frontage railings.
    for (const w of solidWalls) {
      if (Math.abs(w.x - p.x) > 3.2 || Math.abs(w.y - p.y) > 3.2) continue;
      const wd = kit[w.part];
      if (!wd) continue;
      const isOpenRail = w.part === "frontage_rail_4m" || w.part === "service_fence_2m";
      const dx = p.x - w.x, dz = p.y - w.y;
      const c = Math.cos(w.yaw), s = Math.sin(w.yaw);
      const lx = dx * c - dz * s;
      const lz = dx * s + dz * c;
      const backDepth = isOpenRail ? -0.18 : wd.bbox_min[2] * w.sz - hd * 0.55;
      const minX = wd.bbox_min[0] * w.sx - hw * 0.45;
      const maxX = wd.bbox_max[0] * w.sx + hw * 0.45;
      const maxZ = wd.bbox_max[2] * w.sz + hd * 0.55;
      if (lx > minX && lx < maxX && lz > backDepth && lz < maxZ) return false;
    }
    return true;
  }

  function tryAdd(p: Placement, minGap = 4.2, samePartGap = 19, checkOverlap = true, checkScene = false): boolean {
    const dims = kit[p.part];
    if (!dims) return false;
    const vol = kitVolume(p, dims);
    if (occupiedCells(grid, vol, "open").length > 0) return false;
    // Nothing of the upper city stands in the opening over the lower promenade, and no street piece (signs hang on
    // their buildings) where the deck beside a base is open.
    if (p.elev >= 0 && inOverlook(overlook, p.x, p.y)) return false;
    if (p.elev >= 0 && !p.part.startsWith("sign_") && overDrop(open, vol)) return false;
    if (checkScene && !clearOfFurnitureAndLanterns(p, dims)) return false;
    if (checkOverlap) {
      for (const prev of out) {
        if (prev.part.startsWith("skyline_tower_") !== p.part.startsWith("skyline_tower_")) continue;
        const d = Math.hypot(prev.x - p.x, prev.y - p.y);
        if (d < minGap) return false;
        if (prev.part === p.part && d < samePartGap) return false;
      }
    } else if (isGroundFixture(p.part)) {
      for (const prev of out) {
        if (!isGroundFixture(prev.part)) continue;
        if (Math.hypot(prev.x - p.x, prev.y - p.y) < Math.max(1.25, minGap)) return false;
      }
    }
    out.push(p);
    return true;
  }

  /** Try placing a sidewalk fixture at (x, y) and fall back to small nearby tangent/setback nudges if blocked by a bench/lantern. */
  function tryAddNudged(
    part: string,
    x: number,
    y: number,
    yaw: number,
    opts: { elev: number; sx: number; sy: number; sz: number; solid: boolean },
    minGap: number,
    samePartGap: number,
    nudges: readonly [number, number][] = [
      [0, 0], [0, 0.18], [0, -0.18], [-0.9, 0], [0.9, 0],
      [-0.9, 0.18], [0.9, 0.18], [-1.7, 0], [1.7, 0], [-2.3, 0.15], [2.3, 0.15],
    ],
  ): boolean {
    const c = Math.cos(yaw), s = Math.sin(yaw);
    for (const [tx, nz] of nudges) {
      const px = x + c * tx + s * nz;
      const py = y - s * tx + c * nz;
      if (tryAdd(place(part, "scenery", px, py, yaw, opts), minGap, samePartGap, false, true)) return true;
    }
    return false;
  }

  // 1. Base hero SHOP storefront bay + glowing CREDENCE sign + raised skyline towers + full perimeter sidewalk dressing.
  const shopBayPart = pick("base_shop_bay");
  const towerA = pick("skyline_tower_a");
  const towerB = pick("skyline_tower_b");
  const bollardPart = pick("street_bollard_lamp");
  const vendingPart = pick("vending_glow");
  const bikePart = pick("street_bike");
  const signboardPart = pick("neon_signboard");
  const lampPart = pick("street_lamp_neon");
  const roofAcPart = pick("roof_ac");
  const roofVentPart = pick("roof_vent");
  const credenceSign = pick("sign_credence", "sign_shop");
  const bladeViolet = pick("sign_blade_opaline", "sign_opaline");
  const bladeCyan = pick("sign_blade_sirene", "sign_sirene");

  for (const base of map.bases) {
    const west = base.team === "A";
    const side = west ? -1 : 1;
    const polar = (deg: number, dr: number): [number, number] => {
      const a = side * (deg * Math.PI / 180);
      const r = base.r + dr;
      return [base.x + Math.sin(a) * r, base.y - Math.cos(a) * r];
    };

    // Hero illuminated 3-window SHOP bay right along the NW/NE base rim (deg 59°), clear of shop_terminal (53°).
    if (shopBayPart) {
      const ang = side * (59 * Math.PI / 180);
      const [sx, sz] = polar(59, 1.46);
      tryAdd(place(shopBayPart, "scenery", sx, sz, -ang, {
        elev: ROOF_Y, sx: 0.88, sy: 0.84, sz: 0.90, solid: true,
      }), 1.0, 1.0, false);
    }

    // Glowing CREDENCE fascia sign on the adjacent north Credence bay.
    if (credenceSign) {
      const bay = buildings
        .filter(b => (b.kind === "credence" || b.kind === "credence-gallery") && Math.hypot(b.x - base.x, b.y - base.y) < base.r + 12)
        .sort((a, b) => (a.kind === "credence" ? 0 : 1) - (b.kind === "credence" ? 0 : 1))[0];
      if (bay) {
        const [fx, fz] = bayPoint(bay, 0, bay.depth * 0.50 + 0.08);
        tryAdd(place(credenceSign, "scenery", fx, fz, bay.yaw, { elev: ROOF_Y + 0.85, sx: 0.90, sy: 0.90, sz: 1, solid: true }), 1.5, 10);
      }
    }

    // Layered cyberpunk skyline rising unmistakably in the upper-left overlook cut (deg 24°..50° directly above CREDENCE
    // and deg 68°..86° left of SHOP) — elevated so glowing golden/cyan window storeys & neon fins are clearly in frame at 52°!
    if (towerA && towerB) {
      const yawIn = west ? 0.46 : -0.46;
      const yawIn2 = west ? 0.86 : -0.86;
      const [t1x, t1z] = polar(41, 3.0);
      const [t2x, t2z] = polar(31, 3.4);
      const [t3x, t3z] = polar(70, 3.4);
      const [t4x, t4z] = polar(80, 4.0);
      const [t5x, t5z] = polar(36, 6.2);
      const [t6x, t6z] = polar(27, 8.2);
      const [t7x, t7z] = polar(74, 8.2);
      const skylineSpecs: readonly [string, number, number, number, number, number][] = [
        [towerB, t1x, t1z, -2.4, 0.94, yawIn],
        [towerA, t2x, t2z, -2.8, 0.92, yawIn * 0.68],
        [towerA, t3x, t3z, -3.2, 0.94, yawIn2],
        [towerB, t4x, t4z, -3.6, 0.94, yawIn2],
        [towerA, t5x, t5z, -1.8, 1.02, yawIn],
        [towerB, t6x, t6z, -1.4, 1.08, yawIn * 0.65],
        [towerA, t7x, t7z, -2.2, 1.06, yawIn2],
      ];
      const raised = skylineSpecs.map(([part, x, z, elev, sc, yaw]) => tryAdd(place(part, "scenery", x, z, yaw, {
        elev, sx: sc, sy: sc, sz: sc, solid: false,
      }), 3.0, 4.0, false));
      // Tall glowing violet & cyan vertical neon blades perched on the two close towers: a blade whose tower could not
      // be placed would hang in the air.
      if (bladeViolet && raised[0]) {
        const [bx, bz] = polar(42, 2.3);
        tryAdd(place(bladeViolet, "scenery", bx, bz, yawIn, {
          elev: 2.2, sx: 1.14, sy: 1.14, sz: 1.1, solid: false,
        }), 2.0, 6.0, false);
      }
      if (bladeCyan && raised[1]) {
        const [bx, bz] = polar(31, 2.5);
        tryAdd(place(bladeCyan, "scenery", bx, bz, yawIn * 0.68, {
          elev: 2.0, sx: 1.14, sy: 1.14, sz: 1.1, solid: false,
        }), 2.0, 6.0, false);
      }
    }

    // Complete perimeter dressing across EVERY visible stretch of the base rim — north-center, north-east, east wall,
    // south rim, and west overlook: streetlamps, vending machines, neon signboards, parked bikes, and varied bollards
    // (all strictly off walkable ground and collision-checked against buildings, benches, lanterns, and walls).
    if (lampPart) {
      for (const deg of [-52, -36, -22, -8, 6, 20, 36, 50, 68, 86, 108, 134, 158, -158, -130, -102, -74]) {
        const ang = side * (deg * Math.PI / 180);
        const [lx, lz] = polar(deg, 0.88);
        tryAddNudged(lampPart, lx, lz, -ang, {
          elev: ROOF_Y, sx: 1.0, sy: 1.0, sz: 1.0, solid: true,
        }, 1.5, 2.8);
      }
    }
    if (vendingPart) {
      for (const deg of [-44, -26, -12, 2, 16, 73, 118, 148, -142, -88]) {
        const ang = side * (deg * Math.PI / 180);
        const [vx, vz] = polar(deg, 1.12);
        tryAddNudged(vendingPart, vx, vz, -ang, {
          elev: ROOF_Y, sx: 0.98, sy: 0.96, sz: 0.98, solid: true,
        }, 1.6, 4.0);
      }
    }
    if (signboardPart) {
      for (const deg of [-32, -16, 11, 47, 78, 126, 166, -150, -116, -64]) {
        const ang = side * (deg * Math.PI / 180);
        const [nx, nz] = polar(deg, 0.96);
        tryAddNudged(signboardPart, nx, nz, -ang, {
          elev: ROOF_Y, sx: 0.94, sy: 0.92, sz: 0.94, solid: true,
        }, 1.5, 3.8);
      }
    }
    if (bikePart) {
      for (const [deg, dr, yawOff] of [[-40, 1.02, 1.25], [-18, 1.02, 1.25], [2, 1.05, 1.30], [20, 1.02, 1.25], [66, 1.00, 1.35], [82, 1.02, 1.45], [140, 1.05, 1.30], [-95, 1.02, 1.30]] as const) {
        const ang = side * (deg * Math.PI / 180);
        const [bx, bz] = polar(deg, dr);
        tryAddNudged(bikePart, bx, bz, -ang + side * yawOff, {
          elev: ROOF_Y, sx: 1.0, sy: 1.0, sz: 1.0, solid: true,
        }, 1.4, 3.6);
      }
    }
    if (bollardPart) {
      for (const deg of [-48, -28, -14, -2, 14, 30, 44, 71, 92, 114, 144, 172, -164, -136, -108, -80]) {
        const ang = side * (deg * Math.PI / 180);
        const [px, pz] = polar(deg, 0.78);
        tryAddNudged(bollardPart, px, pz, -ang, {
          elev: ROOF_Y, sx: 1.0, sy: 1.0, sz: 1.0, solid: true,
        }, 1.3, 2.2);
      }
    }

    // Preserve extra glowing neon accents on lower-city outer skyline towers visible at wider zooms.
    const skylineTowers = lowerCity
      .filter(t => (west ? t.x < -1.5 && t.x > -15 : t.x > map.width + 1.5 && t.x < map.width + 15) && Math.abs(t.y - (base.y - 6)) < 16)
      .sort((a, b) => Math.hypot(a.x - base.x, a.y - (base.y - 8)) - Math.hypot(b.x - base.x, b.y - (base.y - 8)));
    const skylineYaw = west ? 0.62 : -0.62;
    const skylineBlue = pick("sign_overvolt", "sign_sirene");
    if (skylineBlue && skylineTowers[1]) {
      const t = skylineTowers[1];
      const topY = Math.max(1.8, t.bottom + t.height * 0.54);
      tryAdd(place(skylineBlue, "scenery", t.x + (west ? t.depth * 0.45 : -t.depth * 0.45), t.y, skylineYaw, {
        elev: topY, sx: 1.32, sy: 1.32, sz: 1.1, solid: true,
      }), 2.0, 8);
    }
  }

  // 2. Camp accents: fiery vertical BAO sign beside the upper-left noodle corner of each discs wash court (target_camp.jpg).
  const bladeBao = pick("sign_blade_bao", "sign_bao");
  const overvoltSign = pick("sign_overvolt", "sign_sirene");
  for (const camp of map.camps) {
    if (camp.type === "discs" && bladeBao) {
      const outDir = camp.side === "A" ? -1 : 1;
      const baoShop = buildings.find(b => (b.kind === "bao-corner" || b.kind === "bao")
        && Math.hypot(b.x - (camp.x + outDir * 5.9), b.y - (camp.y - 5.1)) < 5.5);
      if (baoShop) {
        const [fx, fz] = bayPoint(baoShop, baoShop.width * 0.34 * -outDir, baoShop.depth * 0.50 + 0.12);
        tryAdd(place(bladeBao, "scenery", fx, fz, baoShop.yaw, { elev: ROOF_Y + 0.28, sx: 0.92, sy: 0.92, sz: 1, solid: true }), 2.0, 12);
      }
    } else if (camp.type === "vendor" && overvoltSign) {
      const shop = buildings.find(b => !SELF_BRANDED.has(b.kind) && Math.hypot(b.x - camp.x, b.y - camp.y) < 12 && Math.cos(b.yaw) > 0.45);
      if (shop) {
        const [fx, fz] = bayPoint(shop, 0, shop.depth * 0.50 + 0.08);
        tryAdd(place(overvoltSign, "scenery", fx, fz, shop.yaw, { elev: ROOF_Y + 0.68, sx: 0.84, sy: 0.84, sz: 1, solid: true }), 2.5, 22);
      }
    }
  }

  // 3. Objective arena accents (LONGWAVE RELAY north framing banks).
  const sireneSign = pick("sign_sirene");
  const opalineSign = pick("sign_opaline");
  for (const obj of map.objectives) {
    if (obj.type !== "relay") continue;
    const frameShops = buildings
      .filter(b => b.y < obj.y - 4 && Math.hypot(b.x - obj.x, b.y - obj.y) < 16 && Math.cos(b.yaw) > 0.35)
      .sort((a, b) => a.x - b.x);
    if (sireneSign && frameShops[0]) {
      const b = frameShops[0];
      const [fx, fz] = bayPoint(b, 0, b.depth * 0.50 + 0.08);
      tryAdd(place(sireneSign, "scenery", fx, fz, b.yaw, { elev: ROOF_Y + 0.68, sx: 0.84, sy: 0.84, sz: 1, solid: true }), 2.5, 14);
    }
    if (opalineSign && frameShops[frameShops.length - 1] && frameShops.length > 1) {
      const b = frameShops[frameShops.length - 1];
      const [fx, fz] = bayPoint(b, 0, b.depth * 0.50 + 0.08);
      tryAdd(place(opalineSign, "scenery", fx, fz, b.yaw, { elev: ROOF_Y + 0.68, sx: 0.84, sy: 0.84, sz: 1, solid: true }), 2.5, 14);
    }
  }

  // 4. Lane & streetfront fascia signs + rhythmic vertical neon blades (3 blade varieties: OPALINE, SIRENE, BAO!).
  const isBackstreet = map.id === "backstreet";
  const laneCycle = [
    pick("sign_overvolt", "sign_sirene"),
    pick("sign_opaline"),
    pick("sign_kestrel", "sign_sirene"),
    pick("sign_credence", "sign_gloss"),
    pick("sign_meridian"),
    pick("sign_bao"),
    pick("sign_sirene"),
    pick("sign_gloss"),
    pick("sign_everrest"),
  ].filter((p): p is string => p !== null);

  const bladeCycle = [
    pick("sign_blade_opaline", "sign_opaline"),
    pick("sign_blade_sirene", "sign_sirene"),
    pick("sign_blade_bao", "sign_meridian"),
  ].filter((p): p is string => p !== null);

  const southFacing = buildings
    .filter(b => Math.cos(b.yaw) > 0.68 && b.width >= 3.1 && b.height >= 2.2
      && !["planter", "planter-hazel", "planter-rain", "bench", "vehicle", "market-hauler"].includes(b.kind))
    .sort((a, b) => a.x - b.x || a.y - b.y);

  let cycleIdx = 0;
  let bladeIdx = 0;
  for (const b of southFacing) {
    let signPart: string | null = null;
    if (!SELF_BRANDED.has(b.kind) && laneCycle.length) {
      if (b.kind === "longwave-arcade") signPart = pick("sign_sirene", "sign_overvolt");
      else if (b.kind === "bao-arcade" || b.kind === "canteen-window") signPart = pick("sign_bao");
      else signPart = laneCycle[cycleIdx++ % laneCycle.length];
    }

    if (signPart) {
      const [fx, fz] = bayPoint(b, 0, b.depth * 0.50 + 0.08);
      // Skip automatic fascia sign on District bottom-lane mid (handled cleanly by heroNorthSpecs with zero duplication).
      const districtBotMid = !isBackstreet && b.y > 110 && b.y < 121 && b.x >= 96 && b.x <= 146;
      if (!districtBotMid) {
        const elev = ROOF_Y + (isBackstreet
          ? Math.min(1.08, Math.max(0.68, b.height * 0.25))
          : Math.min(1.58, Math.max(1.18, b.height * 0.35)));
        const scale = Math.min(0.86, Math.max(0.68, (b.width * 0.52) / 2.5));
        tryAdd(place(signPart, "scenery", fx, fz, b.yaw, { elev, sx: scale, sy: scale, sz: 1, solid: true }), isBackstreet ? 4.8 : 5.8, 28);
      }
    }

    if (bladeCycle.length && b.width >= 3.3 && b.kind !== "spotless") {
      const districtBotMid = !isBackstreet && b.y > 110 && b.y < 121 && b.x >= 96 && b.x <= 146;
      if (!districtBotMid) {
        const bladePart = b.kind.startsWith("bao") ? (pick("sign_blade_bao") ?? bladeCycle[0])
          : (b.kind.startsWith("kestrel") || b.kind.startsWith("longwave") || b.kind === "overvolt")
            ? (bladeIdx % 2 === 0 ? (pick("sign_blade_sirene") ?? bladeCycle[0]) : (pick("sign_blade_opaline") ?? bladeCycle[0]))
          : bladeCycle[bladeIdx % bladeCycle.length];
        const sideX = (bladeIdx % 2 === 0 ? 1 : -1) * (b.width * 0.47);
        const [bx, bz] = bayPoint(b, sideX, b.depth * 0.50 + 0.16);
        const added = tryAdd(place(bladePart, "scenery", bx, bz, b.yaw, {
          elev: ROOF_Y + (isBackstreet ? 0.22 : 0.44), sx: 0.90, sy: 0.90, sz: 1, solid: true,
        }), 3.0, 26);
        if (added) bladeIdx++;
      }
    }
  }

  // 5. East/West-facing alley & side-street storefronts (dresses Backstreet's SERVICE 01 alley AND District cross-alleys!).
  const sideFacing = buildings
    .filter(b => Math.abs(Math.sin(b.yaw)) > 0.65 && b.width >= 3.2 && b.height >= 2.2
      && !["planter", "planter-hazel", "planter-rain", "bench", "vehicle", "market-hauler", "spotless"].includes(b.kind))
    .sort((a, b) => a.y - b.y || a.x - b.x);

  for (const b of sideFacing) {
    // Projecting vertical blade signs angled cleanly into the alley so the 52° camera reads vivid neon along SERVICE 01!
    if (bladeCycle.length) {
      const bladePart = bladeCycle[bladeIdx % bladeCycle.length];
      const [bx, bz] = bayPoint(b, 0, b.depth * 0.50 + 0.16);
      // Slight southward cant (+0.38 toward +Z camera) keeps vertical alley blades clearly legible from the match camera.
      const cantYaw = Math.sin(b.yaw) > 0 ? 0.45 : -0.45;
      const added = tryAdd(place(bladePart, "scenery", bx, bz, cantYaw, {
        elev: ROOF_Y + 0.32, sx: 0.88, sy: 0.88, sz: 1, solid: true,
      }), 3.6, 22);
      if (added) bladeIdx++;
    }
    if (!SELF_BRANDED.has(b.kind) && laneCycle.length) {
      const signPart = laneCycle[cycleIdx++ % laneCycle.length];
      const [fx, fz] = bayPoint(b, 0, b.depth * 0.50 + 0.10);
      tryAdd(place(signPart, "scenery", fx, fz, b.yaw, {
        elev: ROOF_Y + 0.82, sx: 0.78, sy: 0.78, sz: 1, solid: true,
      }), 4.6, 24);
    }
  }

  // 6. In-frame curbside neon streetlamps, illuminated vending machines, sidewalk neon signboards,
  // parked bikes, and varied-colour bollards along EVERY lane on both Backstreet and District!
  const findCurb = (x: number, startY: number, dir: -1 | 1, maxSpan = 10.5): number | null => {
    const probeDims: KitDims = { dims: [0.4, 1.0, 0.4], bbox_min: [-0.2, 0, -0.2], bbox_max: [0.2, 1.0, 0.2] };
    for (let d = 2.0; d <= maxSpan; d += 0.35) {
      const y = startY + dir * d;
      if (y < 2 || y > map.height - 2) return null;
      const vol = kitVolume(place("probe", "scenery", x, y, 0, { elev: 0, sx: 1, sy: 1, sz: 1, solid: true }), probeDims);
      if (occupiedCells(grid, vol, "open").length === 0) return y;
    }
    return null;
  };

  if (isBackstreet) {
    // Backstreet north curb (seated cleanly ON the elevated sidewalk at elev=ROOF_Y, y=31.85..32.12, strictly clear of
    // buildings, walls, and lanterns) — continuous in-frame emitters including right at the center hedge gap x=120!
    const northSlots = [
      42, 47, 52, 57, 62, 67, 72,
      85, 90, 95, 100, 107.2, 113.5, 120.0, 126.5, 132.8, 140, 145, 150, 155,
      168, 173, 178, 183, 188, 193, 198,
    ];
    for (let i = 0; i < northSlots.length; i++) {
      const x = northSlots[i];
      // Iconic warm golden center streetlamp standing in the open gap between the two north mid stealth hedges!
      if (x === 120.0 && lampPart) {
        tryAddNudged(lampPart, x, 31.95, 0, { elev: ROOF_Y, sx: 1.04, sy: 1.00, sz: 1.04, solid: true }, 1.4, 4.0);
        continue;
      }
      if (lampPart && (i % 3 === 0 || x === 113.5 || x === 126.5)) {
        tryAddNudged(lampPart, x, 32.02, 0, { elev: ROOF_Y, sx: 1.0, sy: 0.96, sz: 1.0, solid: true }, 1.5, 5.0);
      } else if (vendingPart && i % 3 === 1) {
        tryAddNudged(vendingPart, x, 31.88, 0, { elev: ROOF_Y, sx: 0.94, sy: 0.90, sz: 0.94, solid: true }, 1.5, 9.0);
      } else if (signboardPart) {
        tryAddNudged(signboardPart, x, 32.00, 0, { elev: ROOF_Y, sx: 0.94, sy: 0.90, sz: 0.94, solid: true }, 1.5, 8.0);
      }
      if (bollardPart && i % 2 === 0) {
        tryAddNudged(bollardPart, x + 2.5, 32.10, 0, { elev: ROOF_Y, sx: 1.00, sy: 0.98, sz: 1.00, solid: true }, 1.3, 4.5);
      }
      if (bikePart && i % 5 === 2) {
        tryAddNudged(bikePart, x + 2.2, 31.92, Math.PI * 0.44, { elev: ROOF_Y, sx: 0.94, sy: 0.94, sz: 0.94, solid: true }, 1.4, 12.0);
      }
    }

    // Continuous Backstreet southern edge (seated ON the south sidewalk at elev=ROOF_Y, y=52.32..53.9 cleanly behind
    // the south wall y=51.50, collision-checked against benches, planters, booths, and Victorian lanterns).
    for (let x = 44, idx = 0; x <= 196; x += 5.5, idx++) {
      if (lampPart && idx % 3 === 0) {
        tryAddNudged(lampPart, x, 52.36, Math.PI, { elev: ROOF_Y, sx: 0.96, sy: 0.92, sz: 0.96, solid: true }, 1.5, 7.0);
      } else if (signboardPart && idx % 3 === 1) {
        tryAddNudged(signboardPart, x, 52.38, Math.PI, { elev: ROOF_Y, sx: 0.90, sy: 0.86, sz: 0.90, solid: true }, 1.5, 9.0);
      } else if (bollardPart) {
        tryAddNudged(bollardPart, x, 52.34, Math.PI, { elev: ROOF_Y, sx: 1.00, sy: 0.98, sz: 1.00, solid: true }, 1.4, 4.5);
      }
      if (bikePart && idx % 4 === 2) {
        tryAddNudged(bikePart, x + 2.6, 52.62, -Math.PI * 0.46, { elev: ROOF_Y, sx: 0.96, sy: 0.96, sz: 0.96, solid: true }, 1.4, 11.0);
      } else if (vendingPart && idx % 5 === 1) {
        tryAddNudged(vendingPart, x + 2.6, 52.95, Math.PI, { elev: ROOF_Y, sx: 0.90, sy: 0.86, sz: 0.90, solid: true }, 1.5, 14.0);
      }
      // Sidewalk utility hardware (vents / AC units) tucked cleanly further back behind the south sidewalk (y = 53.85)
      if (roofVentPart && idx % 2 === 0) {
        tryAddNudged(roofVentPart, x + 1.6, 53.85, Math.PI, { elev: ROOF_Y, sx: 0.92, sy: 0.82, sz: 0.92, solid: true }, 1.5, 6.0);
      } else if (roofAcPart && idx % 4 === 3) {
        tryAddNudged(roofAcPart, x + 1.6, 53.95, Math.PI, { elev: ROOF_Y, sx: 0.88, sy: 0.80, sz: 0.88, solid: true }, 1.5, 9.0);
      }
    }

    // Glowing curb-top brand signs seated cleanly on Backstreet's north sidewalk (elev=ROOF_Y+0.02, right inside the 52° top band!).
    const curbSigns = [
      [50, "sign_overvolt"],
      [64, "sign_bao"],
      [88, "sign_opaline"],
      [98, "sign_kestrel"],
      [108, "sign_credence"],
      [117, "sign_bao"],
      [123, "sign_sirene"],
      [132, "sign_meridian"],
      [142, "sign_opaline"],
      [152, "sign_kestrel"],
      [172, "sign_overvolt"],
      [186, "sign_bao"],
    ] as const;
    for (const [cx, partName] of curbSigns) {
      if (!has(partName)) continue;
      tryAdd(place(partName, "scenery", cx, 31.96, 0, {
        elev: ROOF_Y - 0.14, sx: 0.82, sy: 0.62, sz: 1, solid: true,
      }), 3.0, 14, false);
    }

    // SERVICE 01 / 02 alleys: varied bollards, neon signboards, parked bikes, and projecting blades along BOTH rims.
    for (const ax of [79, 161]) {
      if (bollardPart) {
        for (const ay of [16.5, 21.5, 26.5, 30.8]) {
          tryAdd(place(bollardPart, "scenery", ax - 2.95, ay, Math.PI / 2, { elev: ROOF_Y, sx: 1.0, sy: 1.0, sz: 1.0, solid: true }), 1.4, 3.8, false);
          tryAdd(place(bollardPart, "scenery", ax + 2.95, ay, -Math.PI / 2, { elev: ROOF_Y, sx: 1.0, sy: 1.0, sz: 1.0, solid: true }), 1.4, 3.8, false);
        }
      }
      if (signboardPart) {
        tryAdd(place(signboardPart, "scenery", ax - 3.15, 23.6, Math.PI / 2, { elev: ROOF_Y, sx: 0.88, sy: 0.88, sz: 0.88, solid: true }), 1.4, 8, false);
        tryAdd(place(signboardPart, "scenery", ax + 3.15, 19.2, -Math.PI / 2, { elev: ROOF_Y, sx: 0.88, sy: 0.88, sz: 0.88, solid: true }), 1.4, 8, false);
      }
      if (bikePart) {
        tryAdd(place(bikePart, "scenery", ax - 3.35, 28.4, 0.25, { elev: ROOF_Y, sx: 0.96, sy: 0.96, sz: 0.96, solid: true }), 1.4, 8, false);
      }
      if (bladeCyan) {
        tryAdd(place(bladeCyan, "scenery", ax + 3.05, 22.8, -0.42, {
          elev: ROOF_Y + 0.55, sx: 0.94, sy: 0.94, sz: 1.0, solid: true,
        }), 1.8, 10, false);
      }
      if (bladeViolet) {
        tryAdd(place(bladeViolet, "scenery", ax - 3.05, 25.4, 0.42, {
          elev: ROOF_Y + 0.55, sx: 0.94, sy: 0.94, sz: 1.0, solid: true,
        }), 1.8, 10, false);
      }
      if (credenceSign) {
        tryAdd(place(credenceSign, "scenery", ax + 3.05, 27.6, -0.58, {
          elev: ROOF_Y + 0.85, sx: 0.86, sy: 0.86, sz: 1.0, solid: true,
        }), 1.8, 10, false);
      }
      const roofSign = ax < 120 ? pick("sign_credence", "sign_meridian") : pick("sign_kestrel", "sign_overvolt");
      if (roofSign) {
        const rx = ax < 120 ? ax + 6.4 : ax - 6.4;
        tryAdd(place(roofSign, "scenery", rx, 24.4, 0, {
          elev: ROOF_Y + 3.85, sx: 1.15, sy: 1.15, sz: 1.1, solid: false,
        }), 2.0, 14, false);
      }
      const alleySign = ax < 120 ? pick("sign_sirene", "sign_overvolt") : pick("sign_opaline", "sign_meridian");
      if (alleySign) {
        tryAdd(place(alleySign, "scenery", ax, 14.4, 0, {
          elev: ROOF_Y + 0.55, sx: 0.92, sy: 0.92, sz: 1, solid: true,
        }), 2.5, 18);
      }
    }
  } else {
    // District Top Lane (y ≈ 26.2) & Bottom Lane (y ≈ 125.0): curb-hugging in-frame streetlamps, glowing OVERVOLT
    // vending machines, neon signboards, parked bikes, and varied-colour bollards feeding honest wet-road puddles!
    for (const laneCenterY of [26.2, 125.0]) {
      for (let x = 58, idx = 0; x <= 182; x += 9, idx++) {
        // Leave District's bottom-lane hero storefront avenue (x=101..139) clean for curated flagship facades below.
        const inBottomHero = laneCenterY > 100 && x >= 101 && x <= 139;
        // North curb (facing south +Z into the wet road -> direct planar + baked reflections into mid-lane puddles!)
        const ny = inBottomHero ? null : findCurb(x, laneCenterY, -1, 9.5);
        if (ny !== null) {
          if (lampPart && idx % 2 === 0) {
            tryAdd(place(lampPart, "scenery", x, ny - 0.55, 0, { elev: ROOF_Y, sx: 0.98, sy: 0.95, sz: 0.98, solid: true }), 1.8, 10.0, false);
          } else if (vendingPart && idx % 4 === 1) {
            tryAdd(place(vendingPart, "scenery", x, ny - 0.85, 0, { elev: ROOF_Y, sx: 0.94, sy: 0.92, sz: 0.94, solid: true }), 1.8, 16.0, false);
          } else if (signboardPart && idx % 4 === 3) {
            tryAdd(place(signboardPart, "scenery", x, ny - 0.65, 0, { elev: ROOF_Y, sx: 0.92, sy: 0.92, sz: 0.92, solid: true }), 1.8, 14.0, false);
          }
          if (bollardPart && idx % 2 === 1) {
            tryAdd(place(bollardPart, "scenery", x + 4.2, ny - 0.42, 0, { elev: ROOF_Y, sx: 1.0, sy: 1.0, sz: 1.0, solid: true }), 1.4, 7.0, false);
          }
          if (bikePart && idx % 3 === 2) {
            tryAdd(place(bikePart, "scenery", x + 3.2, ny - 0.85, Math.PI * 0.45, { elev: ROOF_Y, sx: 0.96, sy: 0.96, sz: 0.96, solid: true }), 1.4, 16.0, false);
          }
        }
        // South curb (low bollards, signboards, parked bikes, and lamps facing north into the road's south shoulder)
        // Leave District bottom-lane hero foreground (x=101..139) clean for curated south rail lamps & GLOSS/MERIDIAN framing.
        const sy = inBottomHero ? null : findCurb(x + 4.5, laneCenterY, 1, 9.5);
        if (sy !== null) {
          if (bollardPart && idx % 2 === 0) {
            tryAdd(place(bollardPart, "scenery", x + 4.5, sy + 0.42, Math.PI, { elev: ROOF_Y, sx: 1.0, sy: 1.0, sz: 1.0, solid: true }), 1.4, 7.0, false);
          } else if (signboardPart && idx % 4 === 1) {
            tryAdd(place(signboardPart, "scenery", x + 4.5, sy + 0.62, Math.PI, { elev: ROOF_Y, sx: 0.86, sy: 0.84, sz: 0.86, solid: true }), 1.6, 16.0, false);
          } else if (lampPart && idx % 4 === 3) {
            tryAdd(place(lampPart, "scenery", x + 4.5, sy + 0.55, Math.PI, { elev: ROOF_Y, sx: 0.94, sy: 0.88, sz: 0.94, solid: true }), 1.8, 14.0, false);
          }
        }
      }
    }
    // District Bottom-Lane Transit Avenue hero dressing (05-team-fight, x=100..142, y=108..135):
    // Tall two-storey flagship 3D illuminated storefronts (UNCLE BAO'S Ramen Bar + red-lantern annex, SIRENE Lounge &
    // CREDENCE Gallery, KESTREL holographic corner tower, OVERVOLT alley kiosks), backlit central alley blades,
    // glowing curb props, parked bike, and unobstructed south foreground brand accents.
    const heroBaoFront = pick("hero_bao_front");
    const heroSireneFront = pick("hero_sirene_front");
    const heroKestrelHolo = pick("hero_kestrel_holo");
    const heroBaoAnnex = pick("hero_bao_annex");
    const heroOvervoltKiosk = pick("hero_overvolt_kiosk");
    const baoSign = pick("sign_bao");
    const kestrelSign = pick("sign_kestrel");
    const meridianSign = pick("sign_meridian");

    // 1) Primary north-curb TWO-STOREY hero storefronts (seated strictly on solid north-curb blocks x=104..113.5 & 126.5..136;
    //    elev=ROOF_Y-0.16 & sy=0.90/0.85 drops UNCLE BAO'S, SIRENE, and KESTREL cleanly into py=14..132 with ZERO roof visible!).
    if (heroBaoAnnex) {
      tryAdd(place(heroBaoAnnex, "scenery", 104.95, 116.86, 0, {
        elev: ROOF_Y - 0.16, sx: 0.90, sy: 0.89, sz: 0.96, solid: false,
      }), 0.5, 0.5, false, false);
    }
    if (heroBaoFront) {
      tryAdd(place(heroBaoFront, "scenery", 109.25, 117.00, 0, {
        elev: ROOF_Y - 0.16, sx: 0.88, sy: 0.90, sz: 1.0, solid: false,
      }), 0.5, 0.5, false, false);
    }
    if (heroSireneFront) {
      tryAdd(place(heroSireneFront, "scenery", 129.05, 117.04, 0, {
        elev: ROOF_Y - 0.16, sx: 1.0, sy: 0.90, sz: 1.0, solid: false,
      }), 0.5, 0.5, false, false);
    }
    if (heroKestrelHolo) {
      tryAdd(place(heroKestrelHolo, "scenery", 133.48, 116.86, 0, {
        elev: ROOF_Y - 0.18, sx: 0.96, sy: 0.84, sz: 0.96, solid: false,
      }), 0.5, 0.5, false, false);
    }
    if (heroOvervoltKiosk) {
      // Electric-cyan OVERVOLT kiosks angled cleanly along the inner central-alley shoulders
      for (const [kx, ky, yaw, sx, sy] of [
        [111.9, 113.8, 0.72, 0.98, 1.04],
        [127.8, 113.8, -0.72, 0.98, 1.04],
      ] as const) {
        tryAdd(place(heroOvervoltKiosk, "scenery", kx, ky, yaw, {
          elev: ROOF_Y - 0.04, sx, sy, sz: 0.98, solid: false,
        }), 0.5, 0.5, false, false);
      }
    }

    // 2) Illuminated alley blades, prominent OVERVOLT alley-shoulder marquee, and deep central-alley wall beacons
    //    (all anchored strictly on solid alley walls so vibrant warm-amber & cyan reflections flow down center road!).
    const heroNorthSpecs: readonly [string | null, number, number, number, number, number, number][] = [
      [overvoltSign, 112.10, 113.20, 0.35, ROOF_Y + 1.55, 1.18, 1.04],
      // Far-left electric-cyan corner blade framing the left edge & casting a crisp sapphire-cyan reflection column on far-left road!
      [bladeCyan, 104.85, 117.75, 0.16, ROOF_Y + 0.40, 0.96, 1.12],
      // Vertical alley corner blades framing the central cross-alley mouth (cast crisp warm amber & cyan into mid-road!)
      [bladeBao, 113.45, 117.65, 0.22, ROOF_Y + 0.10, 0.96, 1.04],
      [bladeCyan, 126.55, 117.65, -0.22, ROOF_Y + 0.10, 0.96, 1.04],
      // Deep central-alley warm golden & cyan beacons mounted squarely on solid alley walls (x=112.5..113.1 & x=126.7..127.3)
      [baoSign, 112.9, 116.0, 0.56, ROOF_Y + 0.62, 1.08, 1.02],
      [credenceSign, 126.8, 116.0, -0.56, ROOF_Y + 0.62, 1.08, 1.02],
      [baoSign, 112.6, 113.6, 0.48, ROOF_Y + 1.45, 1.14, 1.04],
      [sireneSign, 127.1, 113.6, -0.48, ROOF_Y + 1.45, 1.14, 1.04],
      [bladeBao, 112.6, 111.8, 0.52, ROOF_Y + 0.28, 1.10, 1.14],
      [bladeCyan, 127.1, 111.8, -0.52, ROOF_Y + 0.28, 1.10, 1.14],
      [overvoltSign, 112.4, 109.6, 0.68, ROOF_Y + 0.72, 1.08, 0.96],
      [kestrelSign, 127.2, 109.6, -0.68, ROOF_Y + 0.72, 1.08, 0.96],
      // Upper-storey alley corner signs (above viewport top -> reflect honestly straight down the center lane in mirrorMap!)
      [baoSign, 113.0, 115.2, 0.32, ROOF_Y + 3.15, 1.24, 1.10],
      [credenceSign, 126.8, 115.2, -0.32, ROOF_Y + 3.15, 1.24, 1.10],
      [baoSign, 111.8, 95.5, 0.15, ROOF_Y + 2.40, 1.45, 1.25],
      [overvoltSign, 128.0, 95.5, -0.15, ROOF_Y + 2.40, 1.45, 1.25],
      // Far outer avenue accents framing far-left & far-right edge reflections
      [overvoltSign, 97.6, 116.8, 0.18, ROOF_Y + 0.62, 0.96, 0.86],
      [credenceSign, 142.4, 116.8, -0.18, ROOF_Y + 0.62, 0.96, 0.86],
    ];
    for (const [part, x, y, yaw, elev, sx, sy] of heroNorthSpecs) {
      if (!part) continue;
      tryAdd(place(part, "scenery", x, y, yaw, { elev, sx, sy, sz: 1, solid: false }), 1.0, 1.0, false, false);
    }
    // Curated streetlamps strictly at alley corners & outer flanks (NEVER standing in front of UNCLE BAO'S or SIRENE glass!)
    // + evenly spaced warm golden pillar lanterns across the visible south foreground guardrail (x=110.2..129.3).
    if (lampPart) {
      for (const [lx, ly, yaw] of [
        [104.0, 117.75, 0], [135.7, 117.75, 0],
        [112.6, 112.4, 0.85], [127.0, 112.4, -0.85],
      ] as const) {
        tryAddNudged(lampPart, lx, ly, yaw, { elev: ROOF_Y, sx: 0.96, sy: 0.94, sz: 0.96, solid: true }, 1.2, 4.2);
      }
    }
    // Low lanterns before the two flagship fronts, as the key image has them. The fronts stand at the very edge of the
    // deck: the lanterns sit on the head of the curb wall, the only ground between the glass and the road.
    if (bollardPart) {
      for (const lx of [105.4, 107.6, 109.8, 111.6, 128.4, 130.6, 132.8, 135.0]) {
        tryAdd(place(bollardPart, "scenery", lx, 118.22, Math.PI, { elev: ROOF_Y, sx: 0.9, sy: 0.8, sz: 0.9, solid: true }), 0.9, 2.2, false, false);
      }
    }
    if (overvoltSign) {
      tryAdd(place(overvoltSign, "scenery", 104.35, 117.45, 0.14, { elev: ROOF_Y + 0.88, sx: 0.72, sy: 0.68, sz: 1, solid: false }), 1.2, 4.0, false, false);
    }

    // The lower promenade under the bottom lane's south balustrade (overlook.ts): lit two-storey fronts stand with
    // their backs to the wall under the lane, their signs just below the rail; between them brand signs hang on the
    // wall itself. The key image shows MERIDIAN below the balustrade on the left and GLOSS on the right.
    if (overlook) {
      const lean = Math.atan(overlook.slope);
      // The fronts are flattened against the wall: seen from the lane's steep camera a deep roof would hide the facade.
      const SLAB = 0.1;
      const front = (part: string | null, x: number, sx: number): void => {
        const dims = part ? kit[part] : undefined;
        if (!part || !dims) return;
        const yaw = x < overlook.apexX ? -lean : lean;
        const y = overlookNorth(overlook, x) + dims.bbox_max[2] * SLAB + 0.05;
        // Tall enough that the sign stands just under the rail.
        const sy = (ROOF_Y - 0.25 - overlook.floor) / dims.bbox_max[1];
        tryAdd(place(part, "scenery", x, y, yaw, { elev: overlook.floor, sx, sy, sz: SLAB, solid: false }), 0.5, 0.5, false, false);
      };
      const row: readonly [string, number, number][] = [
        ["hero_sirene_front", 96.2, 0.92], ["hero_everrest_front", 102.4, 0.92], ["hero_kestrel_holo", 107.3, 0.92],
        ["hero_opaline_front", 116.6, 0.92], ["hero_longwave_front", 122.8, 0.92], ["hero_gloss_front", 128.9, 0.96],
        ["hero_bao_annex", 133.7, 0.92], ["hero_everrest_front", 138.5, 0.92], ["hero_opaline_front", 144.6, 0.92],
      ];
      for (const [part, x, sx] of row) front(pick(part), x, sx);
      // On the bare stretch of wall between KESTREL and OPALINE.
      if (meridianSign) {
        const x = 111.6;
        tryAdd(place(meridianSign, "scenery", x, overlookNorth(overlook, x) + 0.22, -lean, {
          elev: ROOF_Y - 1.75, sx: 1.25, sy: 1.25, sz: 1, solid: false,
        }), 0.5, 0.5, false, false);
      }
    }

    // Lanterns along the whole bottom lane, gate to gate: low pillar lanterns on the north curb between the lit
    // fronts, and a few tall lamps on the south side, widely spaced (the key image's balustrade carries four in the
    // frame). They follow the lane's centre line (the loop above probes from one fixed y and so never reaches the
    // curbs where the lane bends north).
    const bottom = map.lanes.find(l => l.id === "bottom")?.waypoints ?? [];
    if (bollardPart && bottom.length > 1) {
      const centreY = (x: number): number => {
        for (let i = 1; i < bottom.length; i++) {
          const a = bottom[i - 1], b = bottom[i];
          if (x >= a.x && x <= b.x && b.x > a.x) return a.y + ((b.y - a.y) * (x - a.x)) / (b.x - a.x);
        }
        return bottom[bottom.length - 1].y;
      };
      for (let x = 50; x <= 190; x += 6.6) {
        const curb = findCurb(x, centreY(x), -1, 9.5);
        if (curb !== null) tryAddNudged(bollardPart, x, curb - 0.42, 0, { elev: ROOF_Y, sx: 1.1, sy: 1.12, sz: 1.1, solid: true }, 0.9, 2.6);
      }
      // Unevenly spaced, as lamps along a real quay are: between 5 and 8.5 metres apart.
      for (let x = 53; x <= 190; x += 5 + 3.5 * (Math.abs(Math.sin(x * 12.9898) * 43758.5453) % 1)) {
        const curb = findCurb(x, centreY(x), 1, 9.5);
        // On the balustrade itself: behind it the deck is open over the lower promenade.
        if (curb === null) continue;
        const y = overlook && x > overlook.west && x < overlook.east ? overlookNorth(overlook, x) - 0.12 : curb + 0.52;
        tryAdd(place(bollardPart, "scenery", x, y, Math.PI, { elev: ROOF_Y, sx: 1.1, sy: 1.3, sz: 1.1, solid: true }), 1.2, 4.2, false, false);
      }
    }

    // What stands on the south balustrade of the middle block besides its lanterns, as the key image has it: a HOLDFAST
    // service booth at the west corner. It breaks the rail's straight line and gives the near curb height.
    if (overlook) {
      const onRail = (part: string | null, x: number, elev: number, size: number, sz: number): void => {
        if (part) tryAdd(place(part, "scenery", x, overlookNorth(overlook, x) - 0.1, 0, { elev, sx: size, sy: size, sz, solid: true }), 0.5, 0.5, false, false);
      };
      // The booth stands in the line of the balustrade from the road up, tall enough that its sign clears the
      // interface's corner panel.
      onRail(pick("street_holdfast_booth"), 110.75, 0, 1.3, 0.62);
    }

    // Lit two-storey fronts on the north curb of the rest of the lane, one brand each, turned to the lane where it
    // bends (the lane's direction there, in radians) and set behind its edge like the fronts of the middle block.
    for (const [part, x, bend] of [
      ["hero_bao_annex", 57.2, -0.16], ["hero_gloss_front", 63.6, -0.16],
      ["hero_everrest_front", 70.5, -0.16], ["hero_longwave_front", 76.6, -0.16],
      // The sponsor's shop, whole and at its own depth, where the lane straightens before the fight (OPALINE stood here
      // a second time).
      ["hero_higgsfield_front", 94.5, -0.04],
      ["hero_gloss_front", 145.5, 0.04], ["hero_kestrel_holo", 163.4, 0.16], ["hero_bao_annex", 169.5, 0.16],
      ["hero_opaline_front", 176.4, 0.16], ["hero_longwave_front", 182.8, 0.16],
    ] as const) {
      const front = pick(part);
      if (!front || bottom.length < 2) continue;
      const a = [...bottom].reverse().find(w => w.x <= x) ?? bottom[0];
      const b = bottom.find(w => w.x > x) ?? bottom[bottom.length - 1];
      const laneY = a.y + ((b.y - a.y) * (x - a.x)) / Math.max(1e-6, b.x - a.x);
      // Where the lane bends, a front turned to it needs more room behind the curb: step back until it stands clear.
      // A front deeper than the flat ones (2.2 m) keeps its face on their line and takes its depth behind it.
      const deeper = Math.max(0, ((kit[front]?.dims[2] ?? 2.2) - 2.2) / 2);
      for (let back = 7.57 + deeper; back <= 10.6 + deeper; back += 0.5) {
        const placed = tryAdd(place(front, "scenery", x - Math.sin(bend) * back, laneY - Math.cos(bend) * back, bend, {
          elev: ROOF_Y - 0.16, sx: 0.9, sy: 0.9, sz: 1.0, solid: false,
        }), 0.5, 0.5, false, false);
        if (placed) break;
      }
    }

    // The central alley gets its own lanterns, on the corners and along the edges of the two blocks that flank it
    // (nothing may stand on walkable ground): its wet floor returns what really stands there, into the depth.
    if (bollardPart) {
      // They stand among the planting at the blocks' corners, which the furniture check would refuse.
      for (const [bx, by] of [
        [113.6, 117.2], [126.9, 117.2], [113.6, 113.8], [126.9, 113.8], [111.8, 110.6], [128.7, 110.6],
        [110.7, 108.9], [129.8, 108.9],
      ] as const) {
        tryAdd(place(bollardPart, "scenery", bx, by, 0, { elev: ROOF_Y, sx: 1.1, sy: 1.12, sz: 1.1, solid: true }), 0.9, 2.2, false, false);
      }
    }

    // Camp apron edge lanterns & bikes (strictly clear of the 01/SPOTLESS southern pit rim!)
    for (const camp of map.camps) {
      if (camp.type === "discs") {
        const outDir = camp.side === "A" ? -1 : 1;
        if (lampPart) {
          tryAdd(place(lampPart, "scenery", camp.x + outDir * 6.8, camp.y - 3.6, 0, { elev: ROOF_Y, sx: 0.92, sy: 0.90, sz: 0.92, solid: true }), 1.5, 6.0, false);
        }
        if (signboardPart) {
          tryAdd(place(signboardPart, "scenery", camp.x - outDir * 6.4, camp.y - 3.8, 0, { elev: ROOF_Y, sx: 0.88, sy: 0.86, sz: 0.88, solid: true }), 1.5, 8.0, false);
        }
        if (bikePart) {
          tryAdd(place(bikePart, "scenery", camp.x + outDir * 6.9, camp.y - 0.8, outDir * -0.4, { elev: ROOF_Y, sx: 0.94, sy: 0.94, sz: 0.94, solid: true }), 1.4, 8.0, false);
        }
      }
    }
  }

  const mayStand = (p: Placement, moved: boolean): boolean => {
    const vol = kitVolume(p, kit[p.part]);
    // A piece that moves keeps a hand's width from the walkable ground.
    const kept = moved ? { ...vol, width: vol.width + 0.5, depth: vol.depth + 0.5 } : vol;
    return occupiedCells(grid, kept, "open").length === 0 && !inOverlook(overlook, p.x, p.y) && !overDrop(open, vol);
  };
  // A street lamp stands over the figures it lights (1.7 to 2.3 m tall): in its old envelope it was 2.0 to 2.2 m,
  // barely a head above them. Where the larger lamp would reach onto walkable ground it grows in height alone.
  const sized = out.map(p => {
    if (p.part !== lampPart) return p;
    const whole = { ...p, sx: p.sx * LAMP_HEIGHT, sy: p.sy * LAMP_HEIGHT, sz: p.sz * LAMP_HEIGHT };
    return mayStand(whole, false) ? whole : { ...p, sy: p.sy * LAMP_HEIGHT };
  });
  // Free-standing pieces step out of house fronts, towers, lanterns, benches and each other, or are left out. The
  // base's and the camps' own machines (terminal, cradle, crate) and the plan's roof boxes are bodies as well.
  const machines = walls.flatMap(w => (w.layer === "base" || w.layer === "camp" || w.layer === "scenery") && w.solid && kit[w.part]
    ? [kitVolume(w, kit[w.part])] : []);
  return clearStreetPieces(sized, kit, [...buildings.filter(b => b.bottom >= 0), ...lanterns, ...machines], mayStand);
}
