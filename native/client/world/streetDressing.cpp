// What the world view places on the bank besides the kit's own plan: the buildings and furniture of the upper city,
// the lower city, the quay lanterns, the street pieces of streetSigns.ts, and the bodies that need a foundation.
// Shared by worldView.ts and the ground audit, so the audit measures exactly what is drawn.
#include "client/world/streetDressing.h"
#include "client/world/buildings/lodFiles.h"
#include "client/world/buildings/lowerCity.h"
#include "client/world/drawnGround.h"
#include "client/world/solidFootprints.h"
#include "client/world/streetClearance.h"
#include "client/world/streetSigns.h"

namespace cl::client {

/** How deep a bench, planter, van or lantern may reach into a shop front's surveyed box before it goes. */
constexpr double BODY_TOUCH = 0.3;
/** How deep a house of a row may stand in a shop front that was set into the row. */
constexpr double FRONT_TOUCH = 0.5;
/** A sign hangs on a body within this distance of its own box. */
constexpr double SIGN_REACH = 0.2;

base::Ref<StreetDressing> streetDressing(base::Ref<sim::MapData> map, base::Ref<WorldPlan> plan, base::Record<base::Ref<KitDims>> kit) {
  const auto open = openDrop(map);
  const auto placed =
      buildingPlaces(map, plan, kit, shopPlan(map, plan, kit)).map([&](base::Ref<BuildingPlace> b) { return facingTheStreet(map, b); });
  const auto lowerCity = lowerCityPlaces(base::make<LowerCityPlacesMap>({.width = map->width, .height = map->height}), placed);
  // A lantern stands on the deck: none where the deck is open.
  const auto lit =
      lampSites(sceneryGrid(map), plan->placements, base::Array<base::Ref<StreetVolume>>::from(placed)).filter([&](base::Ref<LampSite> l) {
        return !overDrop(open, l);
      });
  const auto signs = streetSignPlacements(map, kit, placed, lowerCity, lit, plan->placements);
  const auto kitBodies = plan->placements.flatMap([&](base::Ref<WorldPlacement> p) {
    return (p->layer == Layer::base_ || p->layer == Layer::camp) && p->solid && kit.has(p->part)
               ? base::Array<base::Ref<StreetDressingFooted>>{base::make<StreetDressingFooted>({*kitVolume(p, kit[p->part]), p->elev})}
               : base::Array<base::Ref<StreetDressingFooted>>{};
  });
  // Benches, planters, vans and lanterns are laid out before the shop fronts and the base's shop bay take their
  // places, and without a look at the camps' crates: one that stands in such a body goes (a bench inside a shop
  // window is worse than one bench fewer).
  const auto fronts = signs.flatMap([&](base::Ref<WorldPlacement> p) {
    return (p->part == "base_shop_bay" || base::startsWith(p->part, "hero_")) && kit.has(p->part)
               ? base::Array<base::Ref<StreetVolume>>{kitVolume(p, kit[p->part])}
               : base::Array<base::Ref<StreetVolume>>{};
  });
  const auto bodies = base::Array<base::Ref<StreetVolume>>::from(kitBodies).concat(fronts);
  const auto free = [&](base::Ref<StreetVolume> v) {
    return bodies.every([&](base::Ref<StreetVolume> body) {
      return penetration(base::make<Footprint>({.x = v->x, .y = v->y, .width = v->width, .depth = v->depth, .yaw = v->yaw}),
                         base::make<Footprint>({.x = body->x, .y = body->y, .width = body->width, .depth = body->depth, .yaw = body->yaw})) <=
             BODY_TOUCH;
    });
  };
  // The bottom lane's shop fronts are set into its row of houses: a house of the row that stands more than half a
  // metre inside such a front (a kiosk in the middle of a shop window) gives way to it.
  const auto besideFronts = [&](base::Ref<StreetVolume> v) {
    return fronts.every([&](base::Ref<StreetVolume> front) {
      return penetration(base::make<Footprint>({.x = v->x, .y = v->y, .width = v->width, .depth = v->depth, .yaw = v->yaw}),
                         base::make<Footprint>({.x = front->x, .y = front->y, .width = front->width, .depth = front->depth, .yaw = front->yaw})) <=
             FRONT_TOUCH;
    });
  };
  const auto streetscape =
      placed.filter([&](base::Ref<BuildingPlace> b) { return isStreetFurniture(base::str(b->kind)) ? free(b) : besideFronts(b); });
  const auto lanterns = lit.filter(free);
  // A sign that hung on a house that gave way, and on nothing that stayed, goes with it.
  const auto gone = placed.filter([&](base::Ref<BuildingPlace> b) { return !isStreetFurniture(base::str(b->kind)) && !streetscape.includes(b); });
  const auto hangsOn = [&](base::Ref<WorldPlacement> sign, base::Ref<StreetVolume> body) {
    const auto box = kitVolume(sign, kit[sign->part]);
    const auto copy = base::make<Footprint>({.x = box->x, .y = box->y, .width = box->width, .depth = box->depth, .yaw = box->yaw});
    copy->width = box->width + 2 * SIGN_REACH;
    copy->depth = box->depth + 2 * SIGN_REACH;
    return penetration(copy, base::make<Footprint>({.x = body->x, .y = body->y, .width = body->width, .depth = body->depth, .yaw = body->yaw})) > 0;
  };
  const auto hung = signs.filter([&](base::Ref<WorldPlacement> p) {
    return !base::startsWith(p->part, "sign_") || !kit.has(p->part) || !gone.some([&](base::Ref<BuildingPlace> b) { return hangsOn(p, b); }) ||
           base::Array<base::Ref<StreetVolume>>::from(streetscape).concat(fronts).some([&](base::Ref<StreetVolume> b) { return hangsOn(p, b); });
  });
  return base::make<StreetDressing>(
      {.streetscape = streetscape,
       .lowerCity = lowerCity,
       .lanterns = lanterns,
       .signs = hung,
       .footed = streetscape.map([&](base::Ref<BuildingPlace> b) { return base::make<StreetDressingFooted>({*b, b->bottom}); }).concat(kitBodies)});
}

}  // namespace cl::client
