// Shared wet neon night look from World.md section 5.1. Browser reference files: none.
#include "CyberlaneNight.h"

const FCyberlaneNight& CyberlaneNight() {
  // Consumers convert the moon direction from three.js axes and fog distances from metres.
  static const FCyberlaneNight Night;
  return Night;
}
