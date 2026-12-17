// Uniform bucket index over the bodies on the map. Rebuilt from the entity list; holds no state of its own.
#pragma once

#include "base/base.h"

namespace cl::sim {

struct Entity;

struct SpatialIndex {
  double size;
  double cols;
  double rows;
  // Bucket contents are buckets[i][0 .. counts[i] - 1]. The arrays only ever grow; a rebuild resets the counts.
  base::Array<base::Array<base::Ref<Entity>>> buckets;
  base::Int32Array counts;
};
CL_FIELDS(SpatialIndex, size, cols, rows, buckets, counts);

base::Ref<SpatialIndex> createSpatialIndex(double width, double height);

/** Bodies are living operatives, drones, structures and neutrals. Insertion follows id order. */
void rebuildSpatialIndex(base::Ref<SpatialIndex> index, base::Array<base::Ref<Entity>> entities);

double bucketCol(base::Ref<SpatialIndex> index, double x);

double bucketRow(base::Ref<SpatialIndex> index, double y);

/** Collects the bodies whose centre lies within `radius` of the point, in bucket order. */
base::Array<base::Ref<Entity>> queryRadius(base::Ref<SpatialIndex> index, double x, double y, double radius, base::Array<base::Ref<Entity>> out);

}  // namespace cl::sim
