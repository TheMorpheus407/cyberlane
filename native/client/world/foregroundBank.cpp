#include "client/world/foregroundBank.h"

#include "base/inexact.h"
#include "client/world/fields.h"

namespace cl::client {

/** A storefront can hide a figure several metres before its feet reach the curb. */
bool foregroundBank(base::Ref<Field> walk, double x, double z, double eyeX, double eyeZ, double reach) {
  const double dx = eyeX - x, dz = eyeZ - z;
  const double distance = base::inexact::hypot(dx, dz);
  if (distance < .001 || sampleField(walk, x, z) > 0) return false;
  const double ux = dx / distance, uz = dz / distance;
  for (double step = .65; step <= reach; step += .65) {
    if (sampleField(walk, x + ux * step, z + uz * step) > -.48) return true;
  }
  return false;
}

}  // namespace cl::client
