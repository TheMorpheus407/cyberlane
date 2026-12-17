#include "client/world/buildings/plots.h"

#include "base/inexact.h"
#include "client/world/shopPlan.h"

namespace cl::client {

static bool touches(base::Ref<StreetVolume> a, base::Ref<StreetVolume> b);

/** A diagonal curb and a shopfront can share an axis-aligned bounding box without touching each other. */
static bool touches(base::Ref<StreetVolume> a, base::Ref<StreetVolume> b) {
  const double dx = a->x - b->x, dy = a->y - b->y;
  const double cosA = base::inexact::cos(a->yaw), sinA = base::inexact::sin(a->yaw);
  const double cosB = base::inexact::cos(b->yaw), sinB = base::inexact::sin(b->yaw);
  const double c = base::abs(cosA * cosB + sinA * sinB);
  const double s = base::abs(sinA * cosB - cosA * sinB);
  return base::abs(dx * cosA - dy * sinA) * 2 < a->width + b->width * c + b->depth * s &&
         base::abs(dx * sinA + dy * cosA) * 2 < a->depth + b->width * s + b->depth * c &&
         base::abs(dx * cosB - dy * sinB) * 2 < b->width + a->width * c + a->depth * s &&
         base::abs(dx * sinB + dy * cosB) * 2 < b->depth + a->width * s + a->depth * c;
}

void Plots::add(base::Ref<StreetVolume> volume) {
  const auto bounds = bayBounds(volume);
  const auto plot = base::make<Plot>({.bounds = bounds, .volume = volume});
  for (double z = base::floor(bounds->top / 8); z <= base::floor(bounds->bottom / 8); z++) {
    auto row = rows.get(z);
    if (!row) {
      row = base::Map<double, base::Array<base::Ref<Plot>>>{};
      rows.set(z, *row);
    }
    for (double x = base::floor(bounds->left / 8); x <= base::floor(bounds->right / 8); x++) {
      const auto bucket = row->get(x);
      if (bucket)
        bucket->push(plot);
      else
        row->set(x, base::Array<base::Ref<Plot>>{plot});
    }
  }
}

bool Plots::available(base::Ref<StreetVolume> volume, base::Ref<Bounds> bounds) {
  for (double z = base::floor(bounds->top / 8); z <= base::floor(bounds->bottom / 8); z++) {
    const auto row = rows.get(z);
    if (!row) continue;
    for (double x = base::floor(bounds->left / 8); x <= base::floor(bounds->right / 8); x++) {
      const auto bucket = row->get(x);
      if (bucket && bucket->some([&](base::Ref<Plot> p) {
            return p->bounds->right > bounds->left && p->bounds->left < bounds->right && p->bounds->bottom > bounds->top &&
                   p->bounds->top < bounds->bottom && touches(p->volume, volume);
          }))
        return false;
    }
  }
  return true;
}

}  // namespace cl::client
