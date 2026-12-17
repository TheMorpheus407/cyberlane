#include "client/world/framePort.h"
#include "base/inexact.h"

namespace cl::client {

static double separation(base::Ref<Rect> a, base::Ref<Rect> b);

base::Ref<PortText> PORT_TEXT() {
  static thread_local const auto value = base::make<PortText>({.width = 4.45, .depth = 0.58});
  return value;
}

static double separation(base::Ref<Rect> a, base::Ref<Rect> b) {
  const double dx = base::max(b->x - (a->x + a->width), a->x - (b->x + b->width));
  const double dy = base::max(b->y - (a->y + a->depth), a->y - (b->y + b->depth));
  return base::max(dx, dy);
}

/** Reserve both the printed field and the whole machined berth, including its ring. */
base::Ref<Point> portLabel(base::Ref<Rect> apron, base::Array<base::Ref<Point>> berths, base::Array<base::Ref<Shop>> shops) {
  const auto occupied = berths.map([&](base::Ref<Point> p) { return base::make<Rect>({{.x = p->x - 1.55, .y = p->y - 1.55}, 3.1, 3.1}); });
  for (const auto& s : shops) {
    occupied.push(base::make<Rect>({{.x = s->x - 2.9 * s->sx, .y = s->y - 2.25 * s->sx}, 5.8 * s->sx, 5.3 * s->sx}));
  }
  double best = -base::Infinity;
  auto point = base::make<Point>({.x = apron->x, .y = apron->y});
  for (double dy = 0.42; dy + PORT_TEXT()->depth < apron->depth - 0.4; dy += 0.25) {
    for (double dx = 0.65; dx + PORT_TEXT()->width < apron->width - 0.4; dx += 0.25) {
      const auto candidate = base::make<Rect>({{.x = apron->x + dx, .y = apron->y + dy}, PORT_TEXT()->width, PORT_TEXT()->depth});
      const double clearance = base::min(occupied.map([&](base::Ref<Rect> r) { return separation(candidate, r); }));
      if (clearance <= best) continue;
      best = clearance;
      point = base::make<Point>({.x = candidate->x, .y = candidate->y + 0.47});
    }
  }
  return point;
}

/** Keep the entire brass frame and its embedded lamps clear of every arrival ring. */
base::Ref<Shop> exchangeMark(base::Ref<Court> base_, base::Ref<Point> nominal) {
  auto best = base::make<Shop>({*nominal, .76});
  double score = -base::Infinity;
  for (const auto& scale : base::Array<double>{1, .90, .80, .72}) {
    const double halfW = 2.99 * scale, halfD = 3.06 * scale;
    for (double dy = -6; dy <= 6; dy += .25) {
      for (double dx = -6; dx <= 6; dx += .25) {
        const double x = nominal->x + dx, y = nominal->y + dy;
        if (base::inexact::hypot(base::abs(x - base_->x) + halfW, base::abs(y - base_->y) + halfD) > base_->r - .18) continue;
        const double clear = base::min(base_->spawns.map([&](base::Ref<Point> p) {
          return base::inexact::hypot(base::max(0, base::abs(p->x - x) - halfW), base::max(0, base::abs(p->y - y) - halfD));
        }));
        const double rank = base::min(0, clear - 1.69) * 1000 + scale * 4 - base::inexact::hypot(dx, dy);
        if (rank > score) {
          score = rank;
          best = base::make<Shop>({{.x = x, .y = y}, scale});
        }
      }
    }
  }
  return best;
}

}  // namespace cl::client
