#include "client/world/fields.h"

#include <tuple>

#include "base/inexact.h"

namespace cl::client {

static base::Record<double, FloorKind> KIND_RANK();
static std::tuple<double, double, double, double> bounds(sim::WalkShape s);
static base::Ref<Field> minField(base::Array<sim::WalkShape> shapes, double width, double height, double step, double range);

base::Ref<Clip> CLIP() {
  static thread_local const auto value = base::make<Clip>({.floorMax = 0.02, .roofMin = 0.05, .wallMin = -0.08});
  return value;
}

base::Array<FloorKind> FLOOR_KINDS() {
  static thread_local const base::Array<FloorKind> value = {FloorKind::lane, FloorKind::alley, FloorKind::trench, FloorKind::base_};
  return value;
}

base::Record<std::string, FloorKind> FLOOR_PART() {
  static thread_local const base::Record<std::string, FloorKind> value = {{FloorKind::lane, "ground_lane_4m"},
                                                                          {FloorKind::alley, "ground_alley_4m"},
                                                                          {FloorKind::trench, "ground_trench_4m"},
                                                                          {FloorKind::base_, "ground_base_4m"}};
  return value;
}

base::Record<FloorKind> TAG_KIND() {
  static thread_local const base::Record<FloorKind> value = {{"lane", FloorKind::lane},  {"alley", FloorKind::alley},   {"pocket", FloorKind::alley},
                                                             {"link", FloorKind::alley}, {"trench", FloorKind::trench}, {"pit", FloorKind::trench},
                                                             {"base", FloorKind::base_}};
  return value;
}

/** Higher wins where shapes overlap (the graybox's paint order). */
static base::Record<double, FloorKind> KIND_RANK() {
  static thread_local const base::Record<double, FloorKind> value = {
      {FloorKind::alley, 0}, {FloorKind::trench, 1}, {FloorKind::lane, 2}, {FloorKind::base_, 3}};
  return value;
}

double shapeDistance(sim::WalkShape s, double x, double y) {
  if (const auto sDisc = s.tryAs<sim::DiscShape>()) return base::inexact::hypot(x - sDisc->x, y - sDisc->y) - sDisc->r;
  const auto sCapsule = s.as<sim::CapsuleShape>();
  const double vx = sCapsule->bx - sCapsule->ax;
  const double vy = sCapsule->by - sCapsule->ay;
  const double len2 = vx * vx + vy * vy;
  const double t = len2 > 0 ? base::max(0, base::min(1, ((x - sCapsule->ax) * vx + (y - sCapsule->ay) * vy) / len2)) : 0;
  return base::inexact::hypot(x - (sCapsule->ax + vx * t), y - (sCapsule->ay + vy * t)) - sCapsule->r;
}

static std::tuple<double, double, double, double> bounds(sim::WalkShape s) {
  if (const auto sDisc = s.tryAs<sim::DiscShape>()) return {sDisc->x - sDisc->r, sDisc->y - sDisc->r, sDisc->x + sDisc->r, sDisc->y + sDisc->r};
  const auto sCapsule = s.as<sim::CapsuleShape>();
  return {base::min(sCapsule->ax, sCapsule->bx) - sCapsule->r, base::min(sCapsule->ay, sCapsule->by) - sCapsule->r,
          base::max(sCapsule->ax, sCapsule->bx) + sCapsule->r, base::max(sCapsule->ay, sCapsule->by) + sCapsule->r};
}

/** Minimum signed distance over `shapes` on a grid of `step`, clamped to +-range (only near each shape is evaluated). */
static base::Ref<Field> minField(base::Array<sim::WalkShape> shapes, double width, double height, double step, double range) {
  const double cols = base::round(width / step);
  const double rows = base::round(height / step);
  const auto d = base::Float32Array(cols * rows).fill(range);
  for (const auto& s : shapes) {
    const auto [x0, y0, x1, y1] = bounds(s);
    const double i0 = base::max(0, base::floor((x0 - range) / step));
    const double i1 = base::min(cols - 1, base::ceil((x1 + range) / step));
    const double j0 = base::max(0, base::floor((y0 - range) / step));
    const double j1 = base::min(rows - 1, base::ceil((y1 + range) / step));
    for (double j = j0; j <= j1; j++) {
      const double y = (j + 0.5) * step;
      for (double i = i0; i <= i1; i++) {
        const double v = shapeDistance(s, (i + 0.5) * step, y);
        const double k = j * cols + i;
        if (v < d[k]) d.set(k, base::max(-range, v));
      }
    }
  }
  return base::make<Field>({.cols = cols, .rows = rows, .step = step, .range = range, .d = d});
}

base::Ref<Field> walkField(base::Ref<sim::MapData> map, double step, double range) {
  return minField(map->walkable, map->width, map->height, step, range);
}

/** The area each floor kind shows on: its shapes minus the shapes of higher rank (max of the two distances). */
base::Record<base::Ref<Field>, FloorKind> kindFields(base::Ref<sim::MapData> map, double step, double range) {
  const base::Record<base::Ref<Field>, FloorKind> out;
  for (const auto& kind : FLOOR_KINDS()) {
    const auto own = minField(map->walkable.filter([&](sim::WalkShape s) { return TAG_KIND().get(CL_GET(s, tag)) == kind; }), map->width, map->height,
                              step, range);
    const auto above = minField(map->walkable.filter([&](sim::WalkShape s) {
      return KIND_RANK()[TAG_KIND().get(CL_GET(s, tag)).orElse(FloorKind::alley)] > KIND_RANK()[kind];
    }),
                                map->width, map->height, step, range);
    for (double i = 0; i < own->d.length(); i++) own->d.set(i, base::max(own->d[i], -above->d[i]));
    out.set(kind, own);
  }
  return out;
}

/** Bilinear sample of a field at a point (outside: +range). */
double sampleField(base::Ref<Field> f, double x, double y) {
  const double fx = x / f->step - 0.5;
  const double fy = y / f->step - 0.5;
  const double i = base::floor(fx);
  const double j = base::floor(fy);
  const double tx = fx - i;
  const double ty = fy - j;
  const auto at = [&](double a, double b) {
    return a < 0 || b < 0 || a >= f->cols || b >= f->rows ? f->range : f->d[b * f->cols + a];
  };
  const double top = at(i, j) * (1 - tx) + at(i + 1, j) * tx;
  const double bottom = at(i, j + 1) * (1 - tx) + at(i + 1, j + 1) * tx;
  return top * (1 - ty) + bottom * ty;
}

/** Independently filtered material masks can all miss a sharp seam inside the finer walk contour. */
base::Opt<FloorKind> floorMaterialAt(double walkDistance, base::Record<base::Ref<Field>, FloorKind> kinds, double x, double y) {
  if (walkDistance >= CLIP()->floorMax) return base::none;
  base::Opt<FloorKind> best = base::none;
  double nearest = base::Infinity;
  for (const auto& kind : FLOOR_KINDS()) {
    const double distance = sampleField(kinds[kind], x, y);
    if (distance < nearest || (distance == nearest && best.has() && KIND_RANK()[kind] > KIND_RANK()[*best])) {
      best = kind;
      nearest = distance;
    }
  }
  return nearest < 0 || walkDistance < 0 ? best : base::none;
}

/** The field as the bytes of the texture the shaders sample (0 = -range, 255 = +range). */
base::Uint8Array fieldBytes(base::Ref<Field> f) {
  const base::Uint8Array out(f->d.length());
  for (double i = 0; i < out.length(); i++) out.set(i, base::round(((f->d[i] + f->range) / (2 * f->range)) * 255));
  return out;
}

/** A field rebuilt from its texture bytes: what the GPU samples (8-bit quantised, then bilinear). */
base::Ref<Field> fieldFromBytes(base::Uint8Array bytes, base::Ref<Field> like, double stride, double channel) {
  const base::Float32Array d(like->cols * like->rows);
  for (double i = 0; i < d.length(); i++) d.set(i, (bytes[i * stride + channel] / 255) * 2 * like->range - like->range);
  const auto copy = base::make<Field>(*like);
  copy->d = d;
  return copy;
}

/** The exact signed distance to the walkable area at a point (all shapes). */
double exactDistance(base::Ref<sim::MapData> map, double x, double y) {
  double best = base::Infinity;
  for (const auto& s : map->walkable) best = base::min(best, shapeDistance(s, x, y));
  return best;
}

}  // namespace cl::client
