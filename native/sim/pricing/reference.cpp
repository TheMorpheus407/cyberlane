// The reference model of dodging that the price function is built on (docs/architecture.md, section 6), as a
// function of plain numbers, so that bots and tests can ask the same question the price function asks.

#include "sim/pricing/reference.h"

namespace cl::sim {

/**
 * Distance within which a travelling shot cannot be walked out of.
 *
 * A target of radius `targetRadius` standing in the middle of the path needs (width / 2 + targetRadius) /
 * targetSpeed to step out. It learns of the shot when the wind-up starts and can act `reaction` seconds later;
 * the shot arrives after windUp + distance / shotSpeed. So it is hit wherever
 * distance <= shotSpeed * ((width / 2 + targetRadius) / targetSpeed + reaction - windUp).
 */
double safeDistance(double shotSpeed, double width, double windUp, double targetRadius, double targetSpeed, double reaction) {
  return base::max(0, shotSpeed * ((width / 2 + targetRadius) / targetSpeed + reaction - windUp));
}

}  // namespace cl::sim
