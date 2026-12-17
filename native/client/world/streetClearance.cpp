#include "client/world/streetClearance.h"

#include <tuple>

#include "base/inexact.h"
#include "client/world/solidFootprints.h"

namespace cl::client {

static base::Set<std::string> FREE_STANDING();
static base::Array<std::tuple<double, double>> axes(base::Ref<Footprint> f);
static double extent(base::Ref<Footprint> f, std::tuple<double, double> axis);

/** The pieces that stand free on a pavement and can step aside: lamps, machines, boards, bikes. */
static base::Set<std::string> FREE_STANDING() {
  static thread_local const auto value = base::Set<std::string>::from(
      base::Array<std::string>{"street_lamp_neon", "street_bollard_lamp", "vending_glow", "neon_signboard", "street_bike"});
  return value;
}
/** Two footprints may touch this deep before one has to move (surveyed boxes are a little larger than the bodies). */
constexpr double TOUCH = 0.1;
/** How far a piece steps aside before it is left out instead. */
constexpr double REACH = 3.2;

static base::Array<std::tuple<double, double>> axes(base::Ref<Footprint> f) {
  const double c = base::inexact::cos(f->yaw), s = base::inexact::sin(f->yaw);
  return {{c, -s}, {s, c}};
}

static double extent(base::Ref<Footprint> f, std::tuple<double, double> axis) {
  const auto [ax, ay] = axis;
  const auto axesResult = axes(f);
  const auto [ux, uy] = axesResult[0];
  const auto [vx, vy] = axesResult[1];
  return base::abs(ux * ax + uy * ay) * f->width / 2 + base::abs(vx * ax + vy * ay) * f->depth / 2;
}

/** How deep two rotated footprints reach into each other: the smallest overlap over their four axes, 0 when apart. */
double penetration(base::Ref<Footprint> a, base::Ref<Footprint> b) {
  double least = base::Infinity;
  for (const auto& axis : axes(a).concat(axes(b))) {
    const double apart = base::abs((b->x - a->x) * std::get<0>(axis) + (b->y - a->y) * std::get<1>(axis));
    const double overlap = extent(a, axis) + extent(b, axis) - apart;
    if (overlap <= 0) return 0;
    least = base::min(least, overlap);
  }
  return least;
}

/**
 * No free-standing street piece stands in a house front, a tower, a lantern, a bench or another piece. A piece that
 * does steps aside by the shortest way (up to 3.2 m, sixteen directions) to ground it may stand on, or is left out:
 * a lamp inside a shop window is worse than one lamp fewer. Everything else keeps its place and order.
 */
base::Array<base::Ref<WorldPlacement>> clearStreetPieces(base::Array<base::Ref<WorldPlacement>> pieces, base::Record<base::Ref<KitDims>> kit,
                                                         base::Array<base::Ref<Footprint>> bodies,
                                                         base::Fn<bool(base::Ref<WorldPlacement> p, bool moved)> mayStand) {
  const auto fixed = bodies.slice();
  // Signs hang on their fronts; what stands on the ground and is no free piece (shop bays, towers) is a body too.
  for (const auto& p : pieces) {
    if (!FREE_STANDING().has(p->part) && !base::startsWith(p->part, "sign_") && kit.has(p->part)) {
      const auto v = kitVolume(p, kit[p->part]);
      fixed.push(base::make<Footprint>({.x = v->x, .y = v->y, .width = v->width, .depth = v->depth, .yaw = v->yaw}));
    }
  }
  const base::Array<base::Ref<Footprint>> placed{};
  const auto free = [&](base::Ref<WorldPlacement> p) {
    const auto own = kitVolume(p, kit[p->part]);
    return fixed.concat(placed).every([&](base::Ref<Footprint> other) {
      return penetration(base::make<Footprint>({.x = own->x, .y = own->y, .width = own->width, .depth = own->depth, .yaw = own->yaw}), other) <=
             TOUCH;
    });
  };
  const base::Array<base::Ref<WorldPlacement>> out{};
  for (const auto& p : pieces) {
    if (!FREE_STANDING().has(p->part) || !kit.has(p->part)) {
      out.push(p);
      continue;
    }
    base::Null<base::Ref<WorldPlacement>> stands = mayStand(p, false) && free(p) ? base::Null<base::Ref<WorldPlacement>>(p) : base::none;
    for (double r = 0.4; !stands && r <= REACH + 1e-9; r += 0.4) {
      for (double k = 0; !stands && k < 16; k++) {
        const auto moved = base::make<WorldPlacement>(*p);
        moved->x = p->x + r * base::inexact::sin(k * base::inexact::PI / 8);
        moved->y = p->y + r * base::inexact::cos(k * base::inexact::PI / 8);
        if (mayStand(moved, true) && free(moved)) stands = moved;
      }
    }
    if (!stands) continue;
    const auto v = kitVolume(*stands, kit[(*stands)->part]);
    placed.push(base::make<Footprint>({.x = v->x, .y = v->y, .width = v->width, .depth = v->depth, .yaw = v->yaw}));
    out.push(*stands);
  }
  return out;
}

}  // namespace cl::client
