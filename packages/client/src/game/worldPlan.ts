// Where every part of the world kit (art/world/kit) goes on a map. Pure: no DOM, no
// three.js, so the plan can be checked against the core's navigation grid in Node (test/worldPlan.test.ts).
//
// The map data stay the truth for movement and sight. Walls follow the zero line of the signed distance to the
// walkable shapes (the capsules and discs the core builds its grid from): the contour is traced by marching squares
// on a 0.25 m field, simplified, and every straight run gets the kit's block edge modules (`wall_2m`, `wall_4m`)
// stretched to its length, with corner posts and caps where the run turns. The maps are almost all slanted capsules
// and discs, so modules on a 2 m raster (the proof scene's way) would put walls up to a metre off the real edge.
// Floor and roof tiles lie on a 4 m grid and are clipped per pixel by the same field (and by a field per floor kind),
// so the visible edge between floor, wall and roof is the contour itself. Everything that looks solid and is not a
// wall of the map (camp tells, shop terminal, re-entry cradle, facades, signs, roof clutter) stands on blocked
// ground, outside every walkable cell; the court hardware, pads and markings are flush with the substrate.
// Planted cover follows the simulation brush grid.
import type { MapData } from "@cyberlane/sim";
import { CLIP, FLOOR_KINDS, FLOOR_PART, ROOF_Y, TAG_KIND, kindFields, sampleField, shapeDistance, walkField } from "./world/fields.ts";
import type { Field, FloorKind } from "./world/fields.ts";
import { simplifyLoop, traceLoops } from "./world/contours.ts";
import { CAMP_TELL, onBlockBehindRim, place, scenery, yawTowards } from "./world/placements.ts";
import type { KitDims, Placement } from "./world/placements.ts";
import { exchangeMark } from "./world/framePort.ts";
import { fitWall, sceneryGrid } from "./world/solidFootprints.ts";
import { edgeStock, isWallRun, wallSill } from "./world/edgeStock.ts";

export * from "./world/fields.ts";
export * from "./world/contours.ts";
export { CAMP_TELL, footprint, hidesNorth, yawTowards } from "./world/placements.ts";
export type { KitDims, Layer, Placement } from "./world/placements.ts";

export interface WorldPlan {
  placements: Placement[];
  /** The contour as closed loops of x, y pairs, walkable on the right-hand side of the direction of travel. */
  loops: number[][];
  walk: Field;
  /** Per floor kind: signed distance to the area where that floor shows. */
  kinds: Record<FloorKind, Field>;
}

export interface PlanOptions {
  /** Kit sizes by part (art/world/world_table.json); parts not listed are not placed. */
  kit: Record<string, KitDims>;
  /** Leave out roof clutter, signs and rim facades. */
  scenery?: boolean;
  /** Body radius of the Relay and the Wrecker (balance objectives). */
  objectiveRadius?: Record<string, number>;
}

export function planWorld(map: MapData, opts: PlanOptions): WorldPlan {
  const kit = opts.kit;
  const has = (part: string): boolean => part in kit;
  const walk = walkField(map);
  const kinds = kindFields(map);
  const out: Placement[] = [];
  const raw = traceLoops(walk);
  const loops = raw.map((l) => simplifyLoop(l, 0.03)).filter((l) => l.length >= 6);

  // ---- walls along the contour
  const kindAt = (x: number, y: number): FloorKind | null => {
    let best: FloorKind | null = null;
    let bestD = 0.3;
    for (const k of FLOOR_KINDS) {
      const d = sampleField(kinds[k], x, y);
      if (d < bestD) {
        bestD = d;
        best = k;
      }
    }
    return best;
  };
  for (const loop of loops) {
    const n = loop.length / 2;
    const segs: { ax: number; ay: number; bx: number; by: number; ex: number; ey: number; nx: number; ny: number; len: number }[] = [];
    for (let k = 0; k < n; k++) {
      const ax = loop[k * 2];
      const ay = loop[k * 2 + 1];
      const bx = loop[((k + 1) % n) * 2];
      const by = loop[((k + 1) % n) * 2 + 1];
      const len = Math.hypot(bx - ax, by - ay);
      if (len < 1e-6) continue;
      const ex = (bx - ax) / len;
      const ey = (by - ay) / len;
      // Walkable on the right: the right of (ex, ey) in a y-down map is (-ey, ex).
      segs.push({ ax, ay, bx, by, ex, ey, nx: -ey, ny: ex, len });
    }
    // 1. Place corner posts first, aligning beveled 90°/angled corners strictly to their real incoming/outgoing wall runs
    //    (skipping tiny <0.45 m marching-squares bevel slivers so corner posts never sit rotated off-axis).
    const loopCorners: { x: number; y: number }[] = [];
    const M = segs.length;
    const isBevel = (i: number): boolean => segs[(i + M) % M].len < 0.45;
    for (let k = 0; k < M; k++) {
      // Only trigger at the entry into a turn (either a direct turn between real runs, or the start of a bevel chain).
      if (isBevel(k)) continue;
      const a = segs[k];
      let j = (k + 1) % M;
      let bevelSteps = 0;
      while (bevelSteps < 4 && isBevel(j)) {
        j = (j + 1) % M;
        bevelSteps++;
      }
      const b = segs[j];
      const dot = a.nx * b.nx + a.ny * b.ny;
      if (dot > Math.cos((25 * Math.PI) / 180)) continue;
      // Corner vertex: exact intersection of lines a & b when a short bevel separates them (clamped near bevel midpoint).
      let cx = a.bx;
      let cy = a.by;
      if (bevelSteps > 0) {
        const mx = (a.bx + b.ax) * 0.5;
        const my = (a.by + b.ay) * 0.5;
        const det = a.ex * b.ey - a.ey * b.ex;
        if (Math.abs(det) > 0.15) {
          const t = ((b.ax - a.bx) * b.ey - (b.ay - a.by) * b.ex) / det;
          const ix = a.bx + a.ex * t;
          const iy = a.by + a.ey * t;
          if (Math.hypot(ix - mx, iy - my) < 0.40) {
            cx = ix;
            cy = iy;
          } else {
            cx = mx;
            cy = my;
          }
        } else {
          cx = mx;
          cy = my;
        }
      }
      if (loopCorners.some(c => Math.hypot(c.x - cx, c.y - cy) < 0.55)) continue;
      let dx = a.nx + b.nx;
      let dy = a.ny + b.ny;
      const dl = Math.hypot(dx, dy);
      if (dl < 1e-3) continue;
      dx /= dl;
      dy /= dl;
      // Turning towards the block (away from the walkable side) means the block's corner juts into the walkable area.
      const convex = b.ex * a.nx + b.ey * a.ny < 0;
      const part = convex ? "wall_corner_out" : "wall_corner_in";
      if (!has(part)) continue;
      loopCorners.push({ x: cx, y: cy });
      out.push(place(part, "wall", cx, cy, yawTowards(dx, dy) - Math.PI / 4, { solid: true }));
    }

    // 2. Place wall runs and edge curbs along the contour, tucking tiny corner bevels strictly inside their
    //    aligned corner post (zero protruding flanges while keeping 99.9%+ contour coverage), and keeping curved
    //    objective pit rims (Relay & Wrecker) as one clean continuous wall without a second parallel trench rail.
    for (const s of segs) {
      const midX = (s.ax + s.bx) * 0.5;
      const midY = (s.ay + s.by) * 0.5;
      const tuckedBevel = s.len < 0.45 && loopCorners.some(c => Math.hypot(c.x - midX, c.y - midY) < 0.50);
      const pieces = s.len <= 4.5 ? 1 : Math.round(s.len / 4);
      const l = s.len / pieces;
      const yaw = yawTowards(s.nx, s.ny);
      for (let q = 0; q < pieces; q++) {
        const cx = s.ax + s.ex * l * (q + 0.5);
        const cy = s.ay + s.ey * l * (q + 0.5);
        const big = l > 2.6 && has("wall_4m");
        const kind = kindAt(cx + s.nx * 0.4, cy + s.ny * 0.4);
        // Short corner bevels (<0.45 m) take a compact flush wall_2m cap tucked inside the corner post so rail bars never protrude.
        const stock = l < 0.45 ? "wall_2m" : edgeStock(cx, cy, l, kind, big, s.ny);
        const part = has(stock) ? stock : big ? "wall_4m" : "wall_2m";
        const stockWidth = kit[part]?.dims[0] ?? (big ? 4 : 2);
        const count = Math.max(1,Math.round(l/stockWidth));
        for (let j=0; j<count; j++) {
          // Two 2 m screens fit the same service bay as one 4 m gallery rail.
          const offset = l*((j+.5)/count-.5);
          out.push(place(part,"wall",cx+s.ex*offset,cy+s.ey*offset,yaw,{
            sx: l / (count * stockWidth),
            sy: tuckedBevel ? 0.85 : 1,
            sz: tuckedBevel ? 0.25 : 1,
            solid: true,
          }));
        }
        if (tuckedBevel) continue;
        const onObjectivePit = map.objectives.some(o => Math.hypot(cx - o.x, cy - o.y) < 11.2);
        const strip = kind === "lane" ? "curb_2m"
          : (kind === "trench" && !onObjectivePit && l >= 0.65) ? "trench_edge_2m" : null;
        if (strip && has(strip)) {
          const depth = kit[strip].bbox_max[2] - kit[strip].bbox_min[2];
          out.push(place(strip, "edge", cx + s.nx * (depth / 2 + 0.06), cy + s.ny * (depth / 2 + 0.06), yaw, { sx: l / 2 }));
        }
      }
    }
  }

  // ---- floor and roof tiles on a 4 m grid, clipped per pixel
  const T = 4;
  const gcols = Math.ceil(map.width / T);
  const grows = Math.ceil(map.height / T);
  for (let gj = 0; gj < grows; gj++) {
    for (let gi = 0; gi < gcols; gi++) {
      const cx = gi * T + T / 2;
      const cy = gj * T + T / 2;
      let block = false;
      const kindsHere = new Set<FloorKind>();
      for (let a = 0; a <= 8; a++) {
        for (let b = 0; b <= 8; b++) {
          const x = Math.min(map.width - 0.01, gi * T + (a * T) / 8);
          const y = Math.min(map.height - 0.01, gj * T + (b * T) / 8);
          if (sampleField(walk, x, y) > CLIP.roofMin - 0.3) block = true;
          for (const k of FLOOR_KINDS) if (sampleField(kinds[k], x, y) < 0.3) kindsHere.add(k);
        }
      }
      if (block && has("roof_4m")) out.push(place("roof_4m", "roof", cx, cy, 0, { elev: ROOF_Y }));
      for (const k of kindsHere) {
        if (!has(FLOOR_PART[k])) continue;
        // Paving courses of the alley floor run along x: turned along the nearest alley (in steps of 90 degrees).
        let yaw = 0;
        if (k === "alley" || k === "trench") {
          let best = Infinity;
          for (const s of map.walkable) {
            if (TAG_KIND[s.tag] !== k || s.shape !== "capsule") continue;
            const d = shapeDistance(s, cx, cy);
            if (d < best) {
              best = d;
              const ang = Math.atan2(s.by - s.ay, s.bx - s.ax);
              const along = Math.abs(Math.cos(ang)) >= Math.abs(Math.sin(ang));
              // Alley courses run along local x, the trench's drain along local z.
              yaw = k === "alley" ? (along ? 0 : Math.PI / 2) : along ? Math.PI / 2 : 0;
            }
          }
        }
        out.push(place(FLOOR_PART[k], "floor", cx, cy, yaw, { floor: k }));
      }
    }
  }

  // Ground-level edging lets units visibly enter the grass on every side.
  for (const c of map.cover) {
    const nx = Math.max(1, Math.round(c.w));
    const ny = Math.max(1, Math.round(c.h));
    const cw = c.w / nx;
    const ch = c.h / ny;
    const x0 = c.x - c.w / 2;
    const y0 = c.y - c.h / 2;
    for (let i = 0; i < nx; i++) {
      for (let j = 0; j < ny; j++) {
        const x = x0 + (i + 0.5) * cw;
        const y = y0 + (j + 0.5) * ch;
        // Grass wherever any part of its square is walkable (the shader clips it at the wall).
        let open = false;
        for (const [ox, oy] of [
          [0, 0],
          [-0.45, -0.45],
          [0.45, -0.45],
          [-0.45, 0.45],
          [0.45, 0.45],
        ]) {
          if (sampleField(walk, x + ox * cw, y + oy * ch) < 0) open = true;
        }
        if (!open || !has("cover_grass_1m")) continue;
        const turn = (i * 7 + j * 3) % 4;
        const swap = turn % 2 === 1;
        out.push(place("cover_grass_1m", "cover", x, y, (turn * Math.PI) / 2, { sx: swap ? ch : cw, sz: swap ? cw : ch }));
      }
    }
    if (has("cover_frame_1m")) {
      for (let i = 0; i < nx; i++) {
        for (const y of [y0, y0 + c.h]) {
          const x = x0 + (i + 0.5) * cw;
          if (sampleField(walk, x, y) < -0.1) out.push(place("cover_frame_1m", "cover", x, y, 0, { sx: cw, sy: 0.44 }));
        }
      }
      for (let j = 0; j < ny; j++) {
        for (const x of [x0, x0 + c.w]) {
          const y = y0 + (j + 0.5) * ch;
          if (sampleField(walk, x, y) < -0.1) out.push(place("cover_frame_1m", "cover", x, y, Math.PI / 2, { sx: ch, sy: 0.44 }));
        }
      }
    }
    if (has("cover_corner")) {
      for (const [x, y] of [
        [x0, y0],
        [x0 + c.w, y0],
        [x0, y0 + c.h],
        [x0 + c.w, y0 + c.h],
      ]) {
        if (sampleField(walk, x, y) < -0.1) out.push(place("cover_corner", "cover", x, y, 0, { sy: 0.44 }));
      }
    }
  }


  // ---- camps: the pad on the floor, the camp's tell on the block just behind the pocket's rim
  for (const camp of map.camps) {
    if (has("camp_pad")) out.push(place("camp_pad", "camp", camp.x, camp.y, 0, { elev: 0.004 }));
    const tell = CAMP_TELL[camp.type];
    if (tell && has(tell)) {
      const p = onBlockBehindRim(walk, camp.x, camp.y, tell, kit[tell], ROOF_Y, [-Math.PI / 2, -Math.PI / 3, (-2 * Math.PI) / 3, -Math.PI / 6, (-5 * Math.PI) / 6, 0, Math.PI]);
      if (p) out.push(p);
    }
  }


  // ---- bases: base floor (tiles above), the ring around the Core, the shop's mark and terminal, the re-entry cradle
  for (const b of map.bases) {
    const away = b.team === "A" ? -1 : 1;
    // The ring lies around the Core, which stands at the plaza's front (a map without one keeps it at the centre).
    const core = map.structures.find((s) => s.kind === "core" && s.team === b.team) ?? b;
    if (has("base_ring_30deg")) for (let k = 0; k < 12; k++) out.push(place("base_ring_30deg", "base", core.x, core.y, (k * Math.PI) / 6, { elev: 0.002,sx:.69,sz:.69 }));
    // The shop on the plaza's back half, away from the lanes (they leave towards the enemy, up and down).
    const shopAng = Math.atan2(-0.6, away * 0.8);
    const sd = b.r - 3.2;
    const sx = b.x + Math.cos(shopAng) * sd;
    const sy = b.y + Math.sin(shopAng) * sd;
    if (has("shop_mark")) {
      const mark = exchangeMark(b,{ x:sx, y:sy });
      out.push(place("shop_mark", "base", mark.x, mark.y, 0, { sx:mark.sx, sz:mark.sx, elev:.003 }));
    }
    if (has("shop_terminal")) {
      const p = onBlockBehindRim(walk, b.x, b.y, "shop_terminal", kit.shop_terminal, ROOF_Y, [shopAng, shopAng + 0.12, shopAng - 0.12, shopAng + 0.25, shopAng - 0.25]);
      if (p) out.push({ ...p, layer: "base" });
    }
    if (has("respawn_cradle") && b.spawns.length > 0) {
      const mx = b.spawns.reduce((s, p) => s + p.x, 0) / b.spawns.length;
      const my = b.spawns.reduce((s, p) => s + p.y, 0) / b.spawns.length;
      const ang = Math.atan2(my - b.y, mx - b.x);
      const p = onBlockBehindRim(walk, b.x, b.y, "respawn_cradle", kit.respawn_cradle, ROOF_Y, [ang, ang + 0.15, ang - 0.15, ang + 0.3, ang - 0.3, ang + 0.5, ang - 0.5]);
      if (p) out.push({ ...p, layer: "base" });
    }
  }

  // ---- scenery: rim facades beyond the map (north, west, east; never south, the camera's side), signs and roof clutter
  if (opts.scenery !== false) scenery(map, walk, kit, out);

  const grid = sceneryGrid(map);
  const placements = out.flatMap(p => {
    if (p.layer !== "wall" || !kit[p.part]) return [p];
    const wall = fitWall(grid, p, kit[p.part]);
    if (!wall) return [];
    return kit.curb_2m && isWallRun(wall) ? [wall,wallSill(wall,kit[p.part],kit.curb_2m)] : [wall];
  });
  return { placements, loops, walk, kinds };
}
