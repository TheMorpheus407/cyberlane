#pragma once

#include <string>

#include "base/base.h"

namespace cl::client {

/** Survey envelopes still locate decals and planting after their old meshes retire. */
bool hasKitModel(std::string name);

base::Set<std::string> generatedStreetKit();

/** Parts whose lit glass and neon are street light sources: they throw pools on the road and show in its mirror. */
base::Set<std::string> selfLitKit();

/** Parts drawn with their glow map in its own colours: the light sources and the base's lit machines. */
base::Set<std::string> glowKit();

/**
 * Pieces that repeat many times along a street or its roofs (District places 1,495 kerbs, 996 wall pieces and 164
 * roof boxes). On the top model tier they are the generator's full mesh only near the camera's focus and the
 * reduced mesh beyond it.
 */
base::Set<std::string> repeatingKit();

/** Wet castings of the street's edges: the shader reads their roughness map and darkens them as stone. */
base::Set<std::string> castingKit();

}  // namespace cl::client
