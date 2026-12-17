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
#include "client/world/worldPlan.h"

#include "base/inexact.h"
#include "client/world/edgeStock.h"
#include "client/world/framePort.h"
#include "client/world/solidFootprints.h"

namespace cl::client {

namespace {
struct PlanWorldSegs {
  double ax;
  double ay;
  double bx;
  double by;
  double ex;
  double ey;
  double nx;
  double ny;
  double len;
};
CL_FIELDS(PlanWorldSegs, ax, ay, bx, by, ex, ey, nx, ny, len);
}  // namespace

base::Ref<WorldPlan> planWorld(base::Ref<sim::MapData> map, base::Ref<PlanOptions> opts) {
  const auto kit = opts->kit;
  const auto has = [&](std::string part) {
    return kit.has(part);
  };
  const auto walk = walkField(map);
  const auto kinds = kindFields(map);
  const base::Array<base::Ref<WorldPlacement>> out{};
  const auto raw = traceLoops(walk);
  const auto loops =
      raw.map([&](base::Array<double> l) { return simplifyLoop(l, 0.03); }).filter([&](base::Array<double> l) { return l.length() >= 6; });

  // ---- walls along the contour
  const auto kindAt = [&](double x, double y) -> base::Null<FloorKind> {
    base::Null<FloorKind> best = base::none;
    double bestD = 0.3;
    for (const auto& k : FLOOR_KINDS()) {
      const auto d = sampleField(kinds[k], x, y);
      if (d < bestD) {
        bestD = d;
        best = k;
      }
    }
    return best;
  };
  for (const auto& loop : loops) {
    const auto n = loop.length() / 2;
    const base::Array<base::Ref<PlanWorldSegs>> segs{};
    for (double k = 0; k < n; k++) {
      const auto ax = loop[k * 2];
      const auto ay = loop[k * 2 + 1];
      const auto bx = loop[base::mod(k + 1, n) * 2];
      const auto by = loop[base::mod(k + 1, n) * 2 + 1];
      const auto len = base::inexact::hypot(bx - ax, by - ay);
      if (len < 1e-6) continue;
      const auto ex = (bx - ax) / len;
      const auto ey = (by - ay) / len;
      // Walkable on the right: the right of (ex, ey) in a y-down map is (-ey, ex).
      segs.push(base::make<PlanWorldSegs>({.ax = ax, .ay = ay, .bx = bx, .by = by, .ex = ex, .ey = ey, .nx = -ey, .ny = ex, .len = len}));
    }
    // 1. Place corner posts first, aligning beveled 90°/angled corners strictly to their real incoming/outgoing wall runs
    //    (skipping tiny <0.45 m marching-squares bevel slivers so corner posts never sit rotated off-axis).
    const base::Array<base::Ref<Point>> loopCorners{};
    const auto M = segs.length();
    const auto isBevel = [&](double i) {
      return segs[base::mod(i + M, M)]->len < 0.45;
    };
    for (double k = 0; k < M; k++) {
      // Only trigger at the entry into a turn (either a direct turn between real runs, or the start of a bevel chain).
      if (isBevel(k)) continue;
      const auto a = segs[k];
      double j = base::mod(k + 1, M);
      double bevelSteps = 0;
      while (bevelSteps < 4 && isBevel(j)) {
        j = base::mod(j + 1, M);
        bevelSteps++;
      }
      const auto b = segs[j];
      const auto dot = a->nx * b->nx + a->ny * b->ny;
      if (dot > base::inexact::cos((25 * base::inexact::PI) / 180)) continue;
      // Corner vertex: exact intersection of lines a & b when a short bevel separates them (clamped near bevel midpoint).
      double cx = a->bx;
      double cy = a->by;
      if (bevelSteps > 0) {
        const auto mx = (a->bx + b->ax) * 0.5;
        const auto my = (a->by + b->ay) * 0.5;
        const auto det = a->ex * b->ey - a->ey * b->ex;
        if (base::abs(det) > 0.15) {
          const auto t = ((b->ax - a->bx) * b->ey - (b->ay - a->by) * b->ex) / det;
          const auto ix = a->bx + a->ex * t;
          const auto iy = a->by + a->ey * t;
          if (base::inexact::hypot(ix - mx, iy - my) < 0.40) {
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
      if (loopCorners.some([&](base::Ref<Point> c) { return base::inexact::hypot(c->x - cx, c->y - cy) < 0.55; })) continue;
      double dx = a->nx + b->nx;
      double dy = a->ny + b->ny;
      const auto dl = base::inexact::hypot(dx, dy);
      if (dl < 1e-3) continue;
      dx /= dl;
      dy /= dl;
      // Turning towards the block (away from the walkable side) means the block's corner juts into the walkable area.
      const auto convex = b->ex * a->nx + b->ey * a->ny < 0;
      const std::string part = convex ? "wall_corner_out" : "wall_corner_in";
      if (!has(part)) continue;
      loopCorners.push(base::make<Point>({.x = cx, .y = cy}));
      out.push(place(part, Layer::wall, cx, cy, yawTowards(dx, dy) - base::inexact::PI / 4, base::make<PlaceOpts>({.solid = true})));
    }

    // 2. Place wall runs and edge curbs along the contour, tucking tiny corner bevels strictly inside their
    //    aligned corner post (zero protruding flanges while keeping 99.9%+ contour coverage), and keeping curved
    //    objective pit rims (Relay & Wrecker) as one clean continuous wall without a second parallel trench rail.
    for (const auto& s : segs) {
      const auto midX = (s->ax + s->bx) * 0.5;
      const auto midY = (s->ay + s->by) * 0.5;
      const auto tuckedBevel =
          s->len < 0.45 && loopCorners.some([&](base::Ref<Point> c) { return base::inexact::hypot(c->x - midX, c->y - midY) < 0.50; });
      const auto pieces = s->len <= 4.5 ? 1 : base::round(s->len / 4);
      const auto l = s->len / pieces;
      const auto yaw = yawTowards(s->nx, s->ny);
      for (double q = 0; q < pieces; q++) {
        const auto cx = s->ax + s->ex * l * (q + 0.5);
        const auto cy = s->ay + s->ey * l * (q + 0.5);
        const auto big = l > 2.6 && has("wall_4m");
        const auto kind = kindAt(cx + s->nx * 0.4, cy + s->ny * 0.4);
        // Short corner bevels (<0.45 m) take a compact flush wall_2m cap tucked inside the corner post so rail bars never protrude.
        const auto stock = l < 0.45 ? "wall_2m" : edgeStock(cx, cy, l, kind, big, s->ny);
        const auto part = has(stock) ? stock : big ? "wall_4m" : "wall_2m";
        const auto stockWidth = kit.has(part) ? kit[part]->dims.get(0).orElse(big ? 4 : 2) : (big ? 4 : 2);
        const auto count = base::max(1, base::round(l / stockWidth));
        for (double j = 0; j < count; j++) {
          // Two 2 m screens fit the same service bay as one 4 m gallery rail.
          const auto offset = l * ((j + .5) / count - .5);
          out.push(place(part, Layer::wall, cx + s->ex * offset, cy + s->ey * offset, yaw,
                         base::make<PlaceOpts>({
                             .sx = l / (count * stockWidth),
                             .sy = tuckedBevel ? 0.85 : 1,
                             .sz = tuckedBevel ? 0.25 : 1,
                             .solid = true,
                         })));
        }
        if (tuckedBevel) continue;
        const auto onObjectivePit =
            map->objectives.some([&](base::Ref<sim::MapObjective> o) { return base::inexact::hypot(cx - o->x, cy - o->y) < 11.2; });
        const base::Null<std::string> strip = kind == FloorKind::lane ? base::Null<std::string>("curb_2m")
                                              : (kind == FloorKind::trench && !onObjectivePit && l >= 0.65)
                                                  ? base::Null<std::string>("trench_edge_2m")
                                                  : base::none;
        if (strip.has() && has(*strip)) {
          const auto depth = kit[*strip]->bbox_max[2] - kit[*strip]->bbox_min[2];
          out.push(place(*strip, Layer::edge, cx + s->nx * (depth / 2 + 0.06), cy + s->ny * (depth / 2 + 0.06), yaw,
                         base::make<PlaceOpts>({.sx = l / 2})));
        }
      }
    }
  }

  // ---- floor and roof tiles on a 4 m grid, clipped per pixel
  const double T = 4;
  const auto gcols = base::ceil(map->width / T);
  const auto grows = base::ceil(map->height / T);
  for (double gj = 0; gj < grows; gj++) {
    for (double gi = 0; gi < gcols; gi++) {
      const auto cx = gi * T + T / 2;
      const auto cy = gj * T + T / 2;
      bool block = false;
      const auto kindsHere = base::Set<FloorKind>{};
      for (double a = 0; a <= 8; a++) {
        for (double b = 0; b <= 8; b++) {
          const auto x = base::min(map->width - 0.01, gi * T + (a * T) / 8);
          const auto y = base::min(map->height - 0.01, gj * T + (b * T) / 8);
          if (sampleField(walk, x, y) > CLIP()->roofMin - 0.3) block = true;
          for (const auto& k : FLOOR_KINDS())
            if (sampleField(kinds[k], x, y) < 0.3) kindsHere.add(k);
        }
      }
      if (block && has("roof_4m")) out.push(place("roof_4m", Layer::roof, cx, cy, 0, base::make<PlaceOpts>({.elev = ROOF_Y})));
      for (const auto& k : kindsHere) {
        if (!has(FLOOR_PART()[k])) continue;
        // Paving courses of the alley floor run along x: turned along the nearest alley (in steps of 90 degrees).
        double yaw = 0;
        if (k == FloorKind::alley || k == FloorKind::trench) {
          double best = base::Infinity;
          for (const auto& s : map->walkable) {
            if (TAG_KIND().get(CL_GET(s, tag)) != k || !s.is<sim::CapsuleShape>()) continue;
            const auto d = shapeDistance(s, cx, cy);
            if (d < best) {
              best = d;
              const auto sCapsule = s.as<sim::CapsuleShape>();
              const auto ang = base::inexact::atan2(sCapsule->by - sCapsule->ay, sCapsule->bx - sCapsule->ax);
              const auto along = base::abs(base::inexact::cos(ang)) >= base::abs(base::inexact::sin(ang));
              // Alley courses run along local x, the trench's drain along local z.
              yaw = k == FloorKind::alley ? (along ? 0 : base::inexact::PI / 2) : along ? base::inexact::PI / 2 : 0;
            }
          }
        }
        out.push(place(FLOOR_PART()[k], Layer::floor, cx, cy, yaw, base::make<PlaceOpts>({.floor = k})));
      }
    }
  }

  // Ground-level edging lets units visibly enter the grass on every side.
  for (const auto& c : map->cover) {
    const auto nx = base::max(1, base::round(c->w));
    const auto ny = base::max(1, base::round(c->h));
    const auto cw = c->w / nx;
    const auto ch = c->h / ny;
    const auto x0 = c->x - c->w / 2;
    const auto y0 = c->y - c->h / 2;
    for (double i = 0; i < nx; i++) {
      for (double j = 0; j < ny; j++) {
        const auto x = x0 + (i + 0.5) * cw;
        const auto y = y0 + (j + 0.5) * ch;
        // Grass wherever any part of its square is walkable (the shader clips it at the wall).
        bool open = false;
        for (const auto& [ox, oy] : base::Array<std::tuple<double, double>>{
                 {0, 0},
                 {-0.45, -0.45},
                 {0.45, -0.45},
                 {-0.45, 0.45},
                 {0.45, 0.45},
             }) {
          if (sampleField(walk, x + ox * cw, y + oy * ch) < 0) open = true;
        }
        if (!open || !has("cover_grass_1m")) continue;
        const auto turn = base::mod(i * 7 + j * 3, 4);
        const auto swap = base::mod(turn, 2) == 1;
        out.push(place("cover_grass_1m", Layer::cover, x, y, (turn * base::inexact::PI) / 2,
                       base::make<PlaceOpts>({.sx = swap ? ch : cw, .sz = swap ? cw : ch})));
      }
    }
    if (has("cover_frame_1m")) {
      for (double i = 0; i < nx; i++) {
        for (const auto& y : base::Array<double>{y0, y0 + c->h}) {
          const auto x = x0 + (i + 0.5) * cw;
          if (sampleField(walk, x, y) < -0.1) out.push(place("cover_frame_1m", Layer::cover, x, y, 0, base::make<PlaceOpts>({.sx = cw, .sy = 0.44})));
        }
      }
      for (double j = 0; j < ny; j++) {
        for (const auto& x : base::Array<double>{x0, x0 + c->w}) {
          const auto y = y0 + (j + 0.5) * ch;
          if (sampleField(walk, x, y) < -0.1)
            out.push(place("cover_frame_1m", Layer::cover, x, y, base::inexact::PI / 2, base::make<PlaceOpts>({.sx = ch, .sy = 0.44})));
        }
      }
    }
    if (has("cover_corner")) {
      for (const auto& [x, y] : base::Array<std::tuple<double, double>>{
               {x0, y0},
               {x0 + c->w, y0},
               {x0, y0 + c->h},
               {x0 + c->w, y0 + c->h},
           }) {
        if (sampleField(walk, x, y) < -0.1) out.push(place("cover_corner", Layer::cover, x, y, 0, base::make<PlaceOpts>({.sy = 0.44})));
      }
    }
  }

  // ---- camps: the pad on the floor, the camp's tell on the block just behind the pocket's rim
  for (const auto& camp : map->camps) {
    if (has("camp_pad")) out.push(place("camp_pad", Layer::camp, camp->x, camp->y, 0, base::make<PlaceOpts>({.elev = 0.004})));
    const auto tell = CAMP_TELL().get(camp->type);
    if (tell.has() && !tell->empty() && has(*tell)) {
      const auto p = onBlockBehindRim(walk, camp->x, camp->y, *tell, kit[*tell], ROOF_Y,
                                      {-base::inexact::PI / 2, -base::inexact::PI / 3, (-2 * base::inexact::PI) / 3, -base::inexact::PI / 6,
                                       (-5 * base::inexact::PI) / 6, 0, base::inexact::PI});
      if (p) out.push(*p);
    }
  }

  // ---- bases: base floor (tiles above), the ring around the Core, the shop's mark and terminal, the re-entry cradle
  for (const auto& b : map->bases) {
    const double away = b->team == sim::TeamName::A ? -1 : 1;
    // The ring lies around the Core, which stands at the plaza's front (a map without one keeps it at the centre).
    const auto core = map->structures.find([&](base::Ref<sim::MapStructure> s) { return s->kind == sim::StructureKind::core && s->team == b->team; });
    const double coreX = core ? (*core)->x : b->x;
    const double coreY = core ? (*core)->y : b->y;
    if (has("base_ring_30deg"))
      for (double k = 0; k < 12; k++)
        out.push(place("base_ring_30deg", Layer::base_, coreX, coreY, (k * base::inexact::PI) / 6,
                       base::make<PlaceOpts>({.elev = 0.002, .sx = .69, .sz = .69})));
    // The shop on the plaza's back half, away from the lanes (they leave towards the enemy, up and down).
    const auto shopAng = base::inexact::atan2(-0.6, away * 0.8);
    const auto sd = b->r - 3.2;
    const auto sx = b->x + base::inexact::cos(shopAng) * sd;
    const auto sy = b->y + base::inexact::sin(shopAng) * sd;
    if (has("shop_mark")) {
      const auto mark = exchangeMark(base::make<Court>({{.x = b->x, .y = b->y}, b->r, b->spawns.map([&](base::Ref<sim::Point> p) {
                                                          return base::make<Point>({.x = p->x, .y = p->y});
                                                        })}),
                                     base::make<Point>({.x = sx, .y = sy}));
      out.push(place("shop_mark", Layer::base_, mark->x, mark->y, 0, base::make<PlaceOpts>({.elev = .003, .sx = mark->sx, .sz = mark->sx})));
    }
    if (has("shop_terminal")) {
      const auto p = onBlockBehindRim(walk, b->x, b->y, "shop_terminal", kit["shop_terminal"], ROOF_Y,
                                      {shopAng, shopAng + 0.12, shopAng - 0.12, shopAng + 0.25, shopAng - 0.25});
      if (p) {
        const auto copy = base::make<WorldPlacement>(**p);
        copy->layer = Layer::base_;
        out.push(copy);
      }
    }
    if (has("respawn_cradle") && b->spawns.length() > 0) {
      const auto mx = b->spawns.reduce([&](double s, base::Ref<sim::Point> p) { return s + p->x; }, 0.0) / b->spawns.length();
      const auto my = b->spawns.reduce([&](double s, base::Ref<sim::Point> p) { return s + p->y; }, 0.0) / b->spawns.length();
      const auto ang = base::inexact::atan2(my - b->y, mx - b->x);
      const auto p = onBlockBehindRim(walk, b->x, b->y, "respawn_cradle", kit["respawn_cradle"], ROOF_Y,
                                      {ang, ang + 0.15, ang - 0.15, ang + 0.3, ang - 0.3, ang + 0.5, ang - 0.5});
      if (p) {
        const auto copy = base::make<WorldPlacement>(**p);
        copy->layer = Layer::base_;
        out.push(copy);
      }
    }
  }

  // ---- scenery: rim facades beyond the map (north, west, east; never south, the camera's side), signs and roof clutter
  if (opts->scenery.orElse(true)) scenery(map, walk, kit, out);

  const auto grid = sceneryGrid(map);
  const auto placements = out.flatMap([&](base::Ref<WorldPlacement> p) -> base::Array<base::Ref<WorldPlacement>> {
    if (p->layer != Layer::wall || !kit.has(p->part)) return {p};
    const auto wall = fitWall(grid, p, kit[p->part]);
    if (!wall) return {};
    return kit.has("curb_2m") && isWallRun(*wall) ? base::Array<base::Ref<WorldPlacement>>{*wall, wallSill(*wall, kit[p->part], kit["curb_2m"])}
                                                  : base::Array<base::Ref<WorldPlacement>>{*wall};
  });
  return base::make<WorldPlan>({.placements = placements, .loops = loops, .walk = walk, .kinds = kinds});
}

}  // namespace cl::client
