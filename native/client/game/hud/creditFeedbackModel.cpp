#include "client/game/hud/creditFeedbackModel.h"

#include "sim/content/data.h"

namespace cl::client {

base::Map<sim::ViewEvent, base::Null<std::variant<double, base::Ref<Point>>>> creditSources(base::Ref<sim::PlayerView> view,
                                                                                            decltype(protocol::MatchStart::map) map) {
  const base::Map<std::string, base::Array<base::Null<std::variant<double, base::Ref<Point>>>>> locations;
  const auto queue = [&](double tick, std::string reason, base::Null<std::variant<double, base::Ref<Point>>> value) {
    const auto key = base::cat(tick, ":", reason);
    const auto positions = locations.get(key).orElse({});
    positions.push(value);
    locations.set(key, positions);
  };
  const base::Map<double, double> deaths;
  for (const auto& [entity, tick] : view->events.flatMap([&](sim::ViewEvent event) {
         const auto eventDeath = event.tryAs<sim::ViewEventDeath>();
         return eventDeath ? base::Array<std::tuple<double, double>>{{eventDeath->entity, eventDeath->tick}}
                           : base::Array<std::tuple<double, double>>{};
       })) {
    deaths.set(entity, tick);
  }
  for (const auto& event : view->events) {
    if (const auto eventKill = event.tryAs<sim::ViewEventKill>()) {
      const auto player = view->players.find([&](base::Ref<sim::PlayerInfo> player) { return player->seat == eventKill->victimSeat; });
      const base::Opt<double> observed = player ? base::Opt<double>(player->entityId) : base::none;
      const base::Null<std::variant<double, base::Ref<Point>>> target =
          observed.has() && deaths.get(*observed) == eventKill->tick ? base::Null<std::variant<double, base::Ref<Point>>>(*observed) : base::none;
      if (eventKill->killerSeat == view->seat)
        queue(eventKill->tick, "kill", target);
      else if (eventKill->assistSeats.includes(view->seat))
        queue(eventKill->tick, "assist", target);
    } else if (const auto eventStructure = event.tryAs<sim::ViewEventStructure>();
               eventStructure && eventStructure->change != sim::StructureChange::restored) {
      const auto target = view->structures.find(
          [&](base::Ref<sim::StructureView> structure) { return structure->id == eventStructure->structure && structure->team != view->team; });
      if (target) queue(eventStructure->tick, "structure", base::make<Point>({.x = target->x, .y = target->y}));
    } else if (const auto eventObjective = event.tryAs<sim::ViewEventObjective>();
               eventObjective && eventObjective->objective == sim::ViewEventObjectiveObjective::wrecker &&
               eventObjective->change == sim::ViewEventObjectiveChange::taken && eventObjective->team == view->team) {
      const auto objective = map->objectives.find([&](base::Ref<sim::MapObjective> objective) { return objective->type == "wrecker"; });
      queue(eventObjective->tick, "wrecker",
            objective ? base::Null<std::variant<double, base::Ref<Point>>>(base::make<Point>({.x = objective->x, .y = objective->y})) : base::none);
    } else if (const auto eventLastHit = event.tryAs<sim::ViewEventLastHit>(); eventLastHit && !eventLastHit->denied) {
      queue(eventLastHit->tick, eventLastHit->kind == sim::ViewEventLastHitKind::drone ? "lastHit" : "camp",
            eventLastHit->target.has() ? base::Null<std::variant<double, base::Ref<Point>>>(*eventLastHit->target) : base::none);
    }
  }
  const base::Map<sim::ViewEvent, base::Null<std::variant<double, base::Ref<Point>>>> result;
  for (const auto& event : view->events) {
    const auto eventCredits = event.tryAs<sim::ViewEventCredits>();
    if (!eventCredits) continue;
    const auto positions = locations.get(base::cat(eventCredits->tick, ":", eventCredits->reason));
    const auto position = positions ? positions->shift() : decltype(positions->shift())(base::none);
    const bool shownByLastHit = (eventCredits->reason == "lastHit" && position.has()) ||
                                (eventCredits->reason == "camp" && position.has() && position->has() && std::holds_alternative<double>(**position));
    if (!shownByLastHit) result.set(event, position.orElse(base::none));
  }
  return result;
}

}  // namespace cl::client
