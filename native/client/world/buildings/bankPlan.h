#pragma once

#include "base/base.h"
#include "client/world/overlook.h"
#include "client/world/shopPlan.h"

namespace cl::client {

struct BankSite {
  double x;
  double y;
  double yaw;
  double bottom;
  double width;
  double depth;
  double height;
};
CL_FIELDS(BankSite, x, y, yaw, bottom, width, depth, height);

/**
 * Close the full drop at both road levels, inside the setback to the first row of shops. Where the upper city is
 * open over the lower promenade (`overlook`), the drop from the deck runs around that opening instead of along the
 * map's south edge.
 */
base::Array<base::Ref<BankSite>> quaySites(double width, double height, base::Null<base::Ref<Overlook>> overlook = base::none);

struct FoundationSitesPlaces : StreetVolume {
  double bottom;
};
CL_FIELDS_EXTENDS(FoundationSitesPlaces, StreetVolume, bottom);

/** `open`: where the deck is cut away inside the map (the drops beside the bases); what stands there needs a foundation too. */
base::Array<base::Ref<BankSite>> foundationSites(
    base::Array<base::Ref<FoundationSitesPlaces>> places, double width, double height,
    base::Fn<bool(double, double)> open = [](double, double) { return false; });

}  // namespace cl::client
