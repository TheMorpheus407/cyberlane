#include "client/world/buildings/bankPlan.h"

#include <tuple>

#include "base/inexact.h"
#include "client/world/buildings/lowerCity.h"
#include "client/world/drawnGround.h"
#include "client/world/overlook.h"
#include "client/world/shopPlan.h"

namespace cl::client {

/**
 * Close the full drop at both road levels, inside the setback to the first row of shops. Where the upper city is
 * open over the lower promenade (`overlook`), the drop from the deck runs around that opening instead of along the
 * map's south edge.
 */
base::Array<base::Ref<BankSite>> quaySites(double width, double height, base::Null<base::Ref<Overlook>> overlook) {
  const base::Array<base::Ref<BankSite>> sites{};
  const auto cityLevelsResult = cityLevels();
  const double deck = cityLevelsResult->deck;
  const double gallery = cityLevelsResult->gallery;
  const double galleryDepth = cityLevelsResult->galleryDepth;
  const double street = cityLevelsResult->street;
  for (const auto& [offset, top, bottom, depth] :
       base::Array<std::tuple<double, double, double, double>>{{0, deck, gallery, .28}, {galleryDepth, gallery, street, .65}}) {
    const auto run = [&](
                         double length, double yaw, base::Fn<std::tuple<double, double>(double)> at,
                         base::Fn<bool(double)> open = [](double) { return false; }) {
      const double count = base::max(1, base::round(length / 4));
      const double pitch = length / count;
      for (double i = 0; i < count; i++) {
        const auto [x, y] = at((i + .5) * pitch);
        if (open(x)) continue;
        // A few centimetres of overlap close the slight bevel on the ends of the castings.
        sites.push(base::make<BankSite>(
            {.x = x, .y = y, .yaw = yaw, .bottom = bottom - .045, .width = pitch + .056, .depth = depth, .height = top - bottom + .045}));
      }
    };
    const double front = offset + depth / 2;
    const auto opening = overlook && top == deck ? overlook : base::none;
    run(width + 2 * offset, base::inexact::PI, [&](double t) { return std::tuple{t - offset, -front}; });
    run(
        width + 2 * offset, 0, [&](double t) { return std::tuple{t - offset, height + front}; },
        [&](double x) { return opening != base::none && x > opening->west && x < opening->east; });
    run(height + 2 * (offset + depth), -base::inexact::PI / 2, [&](double t) { return std::tuple{-front, t - offset - depth}; });
    run(height + 2 * (offset + depth), base::inexact::PI / 2, [&](double t) { return std::tuple{width + front, t - offset - depth}; });
    if (opening) {
      const auto o = *opening;
      const double lean = base::inexact::atan(o->slope);
      // The wall under the balustrade, in two straight runs that meet under the lane's southernmost point.
      for (const auto& [from, to, yaw] : base::Array<std::tuple<double, double, double>>{{o->west, o->apexX, -lean}, {o->apexX, o->east, lean}}) {
        run(base::inexact::hypot(to - from, (to - from) * o->slope), yaw, [&](double t) {
          const double x = from + t * base::inexact::cos(lean);
          return std::tuple{x, overlookNorth(o, x) - depth / 2};
        });
      }
      // Its two ends, from the balustrade to the map's edge.
      for (const auto& [x, yaw] :
           base::Array<std::tuple<double, double>>{{o->west - depth / 2, base::inexact::PI / 2}, {o->east + depth / 2, -base::inexact::PI / 2}}) {
        const double north = overlookNorth(o, x < o->apexX ? o->west : o->east);
        run(height + depth - north, yaw, [&](double t) { return std::tuple{x, north + t}; });
      }
    }
  }
  return sites;
}

/** `open`: where the deck is cut away inside the map (the drops beside the bases); what stands there needs a foundation too. */
base::Array<base::Ref<BankSite>> foundationSites(base::Array<base::Ref<FoundationSitesPlaces>> places, double width, double height,
                                                 base::Fn<bool(double, double)> open) {
  const base::Array<base::Ref<BankSite>> sites{};
  for (const auto& p : places) {
    if (p->bottom < 0) continue;
    const auto b = bayBounds(p);
    if (b->left >= 0 && b->top >= 0 && b->right <= width && b->bottom <= height && !overDrop(open, p)) continue;
    const double bottom = cityLevels()->street;
    const double courses = base::max(1, base::round((p->bottom - bottom) / 4));
    const double step = (p->bottom - bottom) / courses;
    for (double i = 0; i < courses; i++) {
      sites.push(base::make<BankSite>(
          {.x = p->x, .y = p->y, .yaw = p->yaw, .bottom = bottom + i * step - .035, .width = p->width, .depth = p->depth, .height = step + .035}));
    }
  }
  return sites;
}

}  // namespace cl::client
