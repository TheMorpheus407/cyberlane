#include "client/world/propFiles.h"

#include "client/world/modelTier.h"

namespace cl::client {

/** A street prop's files from the coarsest to the one its setting ends on (art/world/gen/furniture/<prop>-<tier>.glb). */
base::Array<std::string> propFiles(std::string prop, WorldQuality quality) {
  return MODEL_TIERS().slice(0, MODEL_TIERS().indexOf(modelTier(quality)) + 1).map([&](ModelTier tier) {
    return base::cat(prop, "-", base::str(tier), ".glb");
  });
}

}  // namespace cl::client
