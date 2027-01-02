// Uniform bucket index over the bodies on the map. Rebuilt from the entity list; holds no state of its own.
#include "sim/world/spatial.h"
#include "sim/types.h"

namespace cl::sim {

static double bucketOf(base::Ref<SpatialIndex> index, double x, double y);

constexpr double BUCKET = 8;

base::Ref<SpatialIndex> createSpatialIndex(double width, double height) {
  const double cols = base::max(1, base::ceil(width / BUCKET));
  const double rows = base::max(1, base::ceil(height / BUCKET));
  const base::Array<base::Array<base::Ref<Entity>>> buckets{};
  for (double i = 0; i < cols * rows; i++) buckets.push(base::Array<base::Ref<Entity>>{});
  return base::make<SpatialIndex>({.size = BUCKET, .cols = cols, .rows = rows, .buckets = buckets, .counts = base::Int32Array(cols * rows)});
}

/** Bodies are living operatives, drones, structures and neutrals. Insertion follows id order. */
void rebuildSpatialIndex(base::Ref<SpatialIndex> index, base::Array<base::Ref<Entity>> entities) {
  const auto buckets = index->buckets;
  const auto counts = index->counts;
  for (double b = 0; b < buckets.length(); b++) {
    if (counts[b] > 0) {
      buckets[b].setLength(0);
      counts.set(b, 0);
    }
  }
  for (const auto& e : entities.peek()) {
    if (!e->alive || e->removed || e->kind == EntityKind::projectile || e->kind == EntityKind::pickup || e->kind == EntityKind::zone) continue;
    const double b = bucketOf(index, e->x, e->y);
    const double count = counts[b];
    counts.set(b, count + 1);
    buckets[b].set(count, e);
  }
}

double bucketCol(base::Ref<SpatialIndex> index, double x) {
  const double c = base::floor(x / index->size);
  return c < 0 ? 0 : c >= index->cols ? index->cols - 1 : c;
}

double bucketRow(base::Ref<SpatialIndex> index, double y) {
  const double r = base::floor(y / index->size);
  return r < 0 ? 0 : r >= index->rows ? index->rows - 1 : r;
}

static double bucketOf(base::Ref<SpatialIndex> index, double x, double y) {
  return bucketRow(index, y) * index->cols + bucketCol(index, x);
}

/** Collects the bodies whose centre lies within `radius` of the point, in bucket order. */
base::Array<base::Ref<Entity>> queryRadius(base::Ref<SpatialIndex> index, double x, double y, double radius, base::Array<base::Ref<Entity>> out) {
  out.setLength(0);
  const double c0 = bucketCol(index, x - radius);
  const double c1 = bucketCol(index, x + radius);
  const double r0 = bucketRow(index, y - radius);
  const double r1 = bucketRow(index, y + radius);
  const double r2 = radius * radius;
  for (double r = r0; r <= r1; r++) {
    for (double c = c0; c <= c1; c++) {
      const auto at = static_cast<std::size_t>(r * index->cols + c);
      const auto& bucket = index->buckets.peek().at(at).peek();
      const auto n = static_cast<std::size_t>(index->counts[static_cast<double>(at)]);
      for (std::size_t i = 0; i < n; i++) {
        const auto& e = bucket[i];
        const double dx = e->x - x;
        const double dy = e->y - y;
        if (dx * dx + dy * dy <= r2) out.push(e);
      }
    }
  }
  return out;
}

}  // namespace cl::sim
