#include "client/world/modelTier.h"

namespace cl::client {

base::Array<ModelTier> MODEL_TIERS() {
  static thread_local const base::Array<ModelTier> value = {ModelTier::low, ModelTier::medium, ModelTier::high, ModelTier::ultra};
  return value;
}

/**
 * The model tier a match draws its street kit and props in. The settings know three qualities until the graphics
 * menu names the model tier itself; the top one draws the delivery.
 */
ModelTier modelTier(WorldQuality quality) {
  return quality == WorldQuality::high ? ModelTier::ultra : *base::enumFrom<ModelTier>(base::str(quality));
}

/** `street_bike-ultra` is the ultra file of `street_bike`; a name without a tier is the file of every tier. */
base::Ref<TierOfFileResult> tierOfFile(std::string stem) {
  for (const auto& tier : MODEL_TIERS()) {
    if (base::endsWith(stem, "-" + base::str(tier)))
      return base::make<TierOfFileResult>({.part = base::slice(stem, 0, -base::length(base::str(tier)) - 1), .tier = tier});
  }
  return base::make<TierOfFileResult>({.part = stem, .tier = base::none});
}

/**
 * The tier a part is drawn in when it was not delivered in the one asked for: the next lower one that exists (a
 * weaker machine must never get more than it asked for), else the next higher one. Null when the part has no tiers.
 */
base::Null<ModelTier> nearestTier(base::Set<ModelTier> has, ModelTier wanted) {
  const double at = MODEL_TIERS().indexOf(wanted);
  for (double i = at; i >= 0; i--)
    if (has.has(MODEL_TIERS()[i])) return MODEL_TIERS()[i];
  for (double i = at + 1; i < MODEL_TIERS().length(); i++)
    if (has.has(MODEL_TIERS()[i])) return MODEL_TIERS()[i];
  return base::none;
}

}  // namespace cl::client
