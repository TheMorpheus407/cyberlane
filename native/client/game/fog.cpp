// The fog of war as drawn: which ground the own team sees, on a 1 m field. It is computed from the own team's
// units in the latest view (radius and line of sight over walls, cover seen only from inside, like the core's
// vision), so it shows the area, never units: those come only from the view. The field fades towards each new
// result so that its edge moves smoothly.
//
// Two sources of M5 follow the core's rule in systems/vision.ts: an own source with `detects` (a Sensor of ESCORT)
// sees into every cover patch (the target's patch counts as its own), and while the own team holds the Relay its
// area (the map's walkable shapes with the Relay's vision tags) is seen without a line of sight, except inside cover
// patches. Tested against the core in test/objectivesFog.test.ts.
#include "client/game/fog.h"

#include "base/inexact.h"
#include "sim/systems/vision.h"

namespace cl::client {

/** The core's shape test of the Relay's area (systems/objectives.ts, inShape): a disc or a capsule. */
bool inWalkShape(WalkShape s, double x, double y) {
  if (const auto sDisc = s.tryAs<sim::DiscShape>()) {
    const double dx = x - sDisc->x;
    const double dy = y - sDisc->y;
    return dx * dx + dy * dy <= sDisc->r * sDisc->r;
  }
  const auto sCapsule = s.as<sim::CapsuleShape>();
  const double abx = sCapsule->bx - sCapsule->ax;
  const double aby = sCapsule->by - sCapsule->ay;
  const double len2 = abx * abx + aby * aby;
  double t = len2 > 0 ? ((x - sCapsule->ax) * abx + (y - sCapsule->ay) * aby) / len2 : 0;
  t = base::max(0, base::min(1, t));
  const double dx = x - (sCapsule->ax + abx * t);
  const double dy = y - (sCapsule->ay + aby * t);
  return dx * dx + dy * dy <= sCapsule->r * sCapsule->r;
}

/** The Relay's area on a map: its walkable shapes with one of the vision tags (none while the Relay is off). */
base::Array<WalkShape> relayArea(base::Ref<sim::MapData> map, base::Opt<base::Array<std::string>> visionTags, bool on) {
  if (!on || !visionTags) return {};
  return map->walkable.filter([&](WalkShape s) { return visionTags->includes(CL_GET(s, tag)); });
}

constexpr double CELL = 1;
constexpr double FADE_PER_SECOND = 7;

namespace {
struct Source {
  double x;
  double y;
  double r;
  double cover;
  /** Sees into every cover patch (a Sensor of ESCORT). */
  bool detects;
};
CL_FIELDS(Source, x, y, r, cover, detects);
}  // namespace

FogField::FogField(base::Ref<Nav> nav, double width, double height, base::Array<WalkShape> relayShapes)
    : cols(base::ceil(width / CELL)),
      rows(base::ceil(height / CELL)),
      value(cols * rows),
      bytes(cols * rows),
      target(cols * rows),
      fading(cols * rows),
      cellCover(cols * rows),
      cellOpen(cols * rows),
      cellRelay(cols * rows),
      nav(nav) {
  for (double j = 0; j < this->rows; j++) {
    for (double i = 0; i < this->cols; i++) {
      const double x = (i + 0.5) * CELL;
      const double y = (j + 0.5) * CELL;
      const double c = j * this->cols + i;
      this->cellCover.set(c, nav->cover(x, y));
      this->cellOpen.set(c, nav->isOpen(x, y) ? 1 : 0);
      // The core shows the holder what stands in the area and is not hidden in cover.
      if (this->cellOpen[c] == 1 && this->cellCover[c] == -1 && relayShapes.some([&](WalkShape s) { return inWalkShape(s, x, y); }))
        this->cellRelay.set(c, 1);
    }
  }
}

/**
 * Recomputes what the own team sees from the vision sources in `view`: every own unit and structure with a
 * vision radius (the view carries them since the M2/M3 merge), judged by the core's own rule (`sourceSees`), so
 * the field matches the core's vision at every cell centre up to the 0.01 m rounding of positions.
 */
void FogField::compute(base::Ref<sim::PlayerView> view) {
  const base::Array<base::Ref<Source>> sources;
  const auto grid = this->nav->grid;
  for (const auto& e : view->entities) {
    if (e->vision > 0)
      sources.push(base::make<Source>({.x = e->x,
                                       .y = e->y,
                                       .r = e->vision,
                                       .cover = sim::visionCover(grid, base::str(e->kind), true, e->x, e->y),
                                       .detects = e->detects == true}));
  }
  for (const auto& s : view->structures)
    if (s->vision > 0) sources.push(base::make<Source>({.x = s->x, .y = s->y, .r = s->vision, .cover = -1, .detects = false}));
  this->sources = sources.length();

  const auto t = this->target;
  t.fill(0);
  const double cols = this->cols;
  for (const auto& s : sources) {
    const double i0 = base::max(0, base::floor((s->x - s->r) / CELL));
    const double i1 = base::min(cols - 1, base::floor((s->x + s->r) / CELL));
    const double j0 = base::max(0, base::floor((s->y - s->r) / CELL));
    const double j1 = base::min(this->rows - 1, base::floor((s->y + s->r) / CELL));
    const double r2 = s->r * s->r;
    for (double j = j0; j <= j1; j++) {
      const double cy = (j + 0.5) * CELL;
      for (double i = i0; i <= i1; i++) {
        const double c = j * cols + i;
        if (t[c] == 255 || this->cellOpen[c] == 0) continue;
        const double cx = (i + 0.5) * CELL;
        const double dx = cx - s->x;
        const double dy = cy - s->y;
        if (dx * dx + dy * dy > r2) continue;
        // A detecting source sees into the target's cover patch: for it that patch counts as its own.
        const double cover = this->cellCover[c];
        if (sim::sourceSees(grid, s->x, s->y, s->r, s->detects ? cover : s->cover, cx, cy, cover)) t.set(c, 255);
      }
    }
  }
  // The Relay: its holder sees its area without a line of sight, except inside cover.
  const auto relay = view->objectives.find([&](base::Ref<sim::ObjectiveView> o) { return o->type == sim::ObjectiveViewType::relay; });
  this->relayOpen = relay != base::none && relay->owner == view->team;
  if (this->relayOpen) {
    const auto cr = this->cellRelay;
    for (double c = 0; c < t.length(); c++)
      if (cr[c] == 1) t.set(c, 255);
  }
  // Light the first metre of wall next to seen ground, so that walls at the edge of sight are not black.
  for (double j = 1; j < this->rows - 1; j++) {
    for (double i = 1; i < cols - 1; i++) {
      const double c = j * cols + i;
      if (this->cellOpen[c] == 1 || t[c] != 0) continue;
      if (t[c - 1] == 255 || t[c + 1] == 255 || t[c - cols] == 255 || t[c + cols] == 255) t.set(c, 200);
    }
  }
  this->newTarget = true;
}

/** Eases the drawn field towards the latest result. `first` jumps straight there. */
void FogField::ease(double seconds, bool first) {
  const double k = first ? 1 : base::min(1, seconds * FADE_PER_SECOND);
  const auto v = this->value;
  const auto t = this->target;
  const auto out = this->bytes;
  // Between snapshots only the moving edges still need interpolation. Compare in storage
  // precision so the partially lit wall cells can settle as well as open ground.
  const double count = this->newTarget ? v.length() : this->fadingCount;
  double active = 0;
  bool changed = false;
  for (double i = 0; i < count; i++) {
    const double c = this->newTarget ? i : this->fading[i];
    const double goal = base::inexact::fround(t[c] / 255);
    const double cur = v[c];
    if (cur == goal) continue;
    double next = cur + (goal - cur) * k;
    if (base::abs(goal - next) < 0.01) next = goal;
    v.set(c, next);
    if (v[c] != goal) this->fading.set(active++, c);
    const double byte = base::round(next * 255);
    if (out[c] != byte) {
      out.set(c, byte);
      changed = true;
    }
  }
  if (changed) {
    this->dirty = true;
    this->version++;
  }
  this->fadingCount = active;
  this->newTarget = false;
}

/** Visibility (0..1) of the ground at a point, for dimming structures in fog. */
double FogField::at(double x, double y) {
  const double i = base::floor(x / CELL);
  const double j = base::floor(y / CELL);
  if (i < 0 || j < 0 || i >= this->cols || j >= this->rows) return 0;
  return this->value[j * this->cols + i];
}

}  // namespace cl::client
