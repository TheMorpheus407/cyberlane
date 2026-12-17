#pragma once

#include <string>

#include "base/base.h"
#include "client/game/render/quality.h"

namespace cl::client {

CL_ENUM_DECLARED(ModelTier);

/** Lowest first. `ultra` is the generator's delivery: the full mesh and every map as it arrived. */
base::Array<ModelTier> MODEL_TIERS();

CL_ENUM(ModelTier, low, medium, high, ultra);

/**
 * The model tier a match draws its street kit and props in. The settings know three qualities until the graphics
 * menu names the model tier itself; the top one draws the delivery.
 */
ModelTier modelTier(WorldQuality quality);

struct TierOfFileResult {
  std::string part;
  base::Null<ModelTier> tier;
};
CL_FIELDS(TierOfFileResult, part, tier);

/** `street_bike-ultra` is the ultra file of `street_bike`; a name without a tier is the file of every tier. */
base::Ref<TierOfFileResult> tierOfFile(std::string stem);

/**
 * The tier a part is drawn in when it was not delivered in the one asked for: the next lower one that exists (a
 * weaker machine must never get more than it asked for), else the next higher one. Null when the part has no tiers.
 */
base::Null<ModelTier> nearestTier(base::Set<ModelTier> has, ModelTier wanted);

/** One file per part out of a directory's files (stem -> value): the wanted tier or its nearest, else the untiered file. */
template <typename T>
base::Record<T> tieredFiles(base::Record<T> files, ModelTier wanted) {
  const base::Map<std::string, base::Set<ModelTier>> tiers;
  const base::Record<T> out;
  for (const auto& stem : files.keys()) {
    const auto tierOfFileResult = tierOfFile(stem);
    const std::string part = tierOfFileResult->part;
    const base::Null<ModelTier> tier = tierOfFileResult->tier;
    if (!tier.has())
      out.set(stem, files[stem]);
    else if (tiers.has(part))
      (*tiers.get(part)).add(*tier);
    else
      tiers.set(part, base::Set<ModelTier>::from(base::Array<ModelTier>{*tier}));
  }
  for (const auto& [part, has] : tiers) {
    const auto tier = nearestTier(has, wanted);
    if (tier.has()) out.set(part, files[base::cat(part, "-", base::str(*tier))]);
  }
  return out;
}

}  // namespace cl::client
