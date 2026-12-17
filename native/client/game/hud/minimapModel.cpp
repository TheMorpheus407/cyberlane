#include "client/game/hud/minimapModel.h"

#include "client/game/hud/formatModel.h"

namespace cl::client {

constexpr double PING_TIME = 2400;

base::Ref<MinimapModelResult> minimapModel(base::Ref<sim::PlayerView> view, base::Null<base::Ref<MapPoint>> position,
                                           base::Array<base::Ref<MapPoint>> footprint, base::Array<MinimapMark> marks,
                                           base::Array<base::Ref<MapPing>> pings, double now) {
  const auto units = view->entities.filter([&](base::Ref<sim::EntityView> entity) {
    return !(entity->id == view->self->id || entity->inert || entity->kind == sim::EntityViewKind::projectile ||
             entity->kind == sim::EntityViewKind::pickup ||
             ((entity->kind == sim::EntityViewKind::drone || entity->kind == sim::EntityViewKind::neutral) && entity->subtype == "wrecker"));
  });
  const auto activePings = pings.filter([&](base::Ref<MapPing> ping) { return now - ping->at < PING_TIME; });
  return base::make<MinimapModelResult>({
      .structures = view->structures.map([](base::Ref<sim::StructureView> s) {
        return base::make<MinimapModelResultStructures>({.x = s->x, .y = s->y, .team = s->team, .status = s->status, .kind = s->kind});
      }),
      .places = marks.filter([](MinimapMark mark) { return mark.is<MinimapMarkRelay>() || mark.is<MinimapMarkWrecker>(); })
                    .map([](MinimapMark mark) -> MinimapModelResultPlaces {
                      const auto timer =
                          mark.is<MinimapMarkRelay>() ? mark.as<MinimapMarkRelay>()->opensIn : mark.as<MinimapMarkWrecker>()->returnsIn;
                      const base::Null<std::string> formatted = timer == base::none ? base::Null<std::string>(base::none) : formatClock(*timer);
                      if (const auto relay = mark.tryAs<MinimapMarkRelay>()) {
                        return base::make<MinimapModelResultPlacesRelay>({**relay, formatted});
                      }
                      return base::make<MinimapModelResultPlacesWrecker>({*mark.as<MinimapMarkWrecker>(), formatted});
                    }),
      .things = marks.filter([](MinimapMark mark) { return mark.is<MinimapMarkPickup>() || mark.is<MinimapMarkMech>(); })
                    .map([](MinimapMark mark) -> base::Union<MinimapMarkPickup, MinimapMarkMech> {
                      if (const auto pickup = mark.tryAs<MinimapMarkPickup>()) return *pickup;
                      return mark.as<MinimapMarkMech>();
                    }),
      .drones = units.filter([](base::Ref<sim::EntityView> unit) { return unit->kind != sim::EntityViewKind::operative; })
                    .map([](base::Ref<sim::EntityView> unit) {
                      return base::make<MinimapModelResultDrones>({.x = unit->x, .y = unit->y, .team = unit->team});
                    }),
      .operatives = units.filter([](base::Ref<sim::EntityView> unit) { return unit->kind == sim::EntityViewKind::operative; })
                        .map([](base::Ref<sim::EntityView> unit) {
                          return base::make<MinimapModelResultOperatives>({.x = unit->x, .y = unit->y, .team = unit->team});
                        }),
      .self = position && view->self->alive ? base::make<MinimapModelResultSelf>({**position, view->team})
                                            : base::Null<base::Ref<MinimapModelResultSelf>>(base::none),
      .footprint = footprint.length() == 4 ? footprint : base::Array<base::Ref<MapPoint>>{},
      .activePings = activePings,
      .rings = activePings.flatMap([&](base::Ref<MapPing> ping) {
        return base::Array<double>{0, 0.35}.flatMap([&](double offset) {
          const double progress = (now - ping->at) / PING_TIME - offset;
          return progress < 0 ? base::Array<base::Ref<MinimapModelResultRings>>{}
                              : base::Array<base::Ref<MinimapModelResultRings>>{
                                    base::make<MinimapModelResultRings>({*ping, 4 + progress * 18, (1 - progress) * 0.9})};
        });
      }),
  });
}

}  // namespace cl::client
