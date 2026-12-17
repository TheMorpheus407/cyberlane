#include "client/game/hud/teamsModel.h"

#include "client/game/hud/formatModel.h"
#include "protocol/messages.h"
#include "sim/content/data.h"
#include "sim/view/types.h"

namespace cl::client {

base::Array<sim::TeamName> TEAMS() {
  static thread_local const base::Array<sim::TeamName> value = {sim::TeamName::A, sim::TeamName::B};
  return value;
}

std::string structureName(std::string kind) {
  if (kind == "outer") return "Outer Node";
  if (kind == "middle") return "Middle Node";
  if (kind == "gate") return "Gate";
  if (kind == "core") return "Core";
  return kind;
}

std::string teamName(sim::TeamName team, sim::TeamName own) {
  return team == own ? "Allies" : "Rivals";
}

base::Array<base::Ref<TeamStripModelResult>> teamStripModel(base::Ref<sim::PlayerView> view, base::Ref<TeamStripModelMatch> match,
                                                            base::Map<double, double> observedRespawns) {
  const base::Array<std::string> order = {"core", "gate", "middle", "outer"};
  const auto teams = TEAMS().map([&](sim::TeamName team) {
    const auto players = view->players.filter([&](base::Ref<sim::PlayerInfo> player) { return player->team == team; });
    const auto structures = view->structures.filter([&](base::Ref<sim::StructureView> structure) { return structure->team == team; });
    const auto cores = structures.filter([&](base::Ref<sim::StructureView> structure) { return structure->kind == "core"; });
    const auto lanes = base::Set<std::string>::from(structures.flatMap([&](base::Ref<sim::StructureView> structure) {
                         return structure->lane.has() ? base::Array<std::string>{*structure->lane} : base::Array<std::string>{};
                       }))
                           .values()
                           .toArray()
                           .sort();
    const auto group = [&](base::Array<base::Ref<sim::StructureView>> items) {
      return items
          .sort([&](base::Ref<sim::StructureView> a, base::Ref<sim::StructureView> b) { return order.indexOf(a->kind) - order.indexOf(b->kind); })
          .map([&](base::Ref<sim::StructureView> structure) {
            const base::Null<double> seconds =
                structure->status == sim::StructureViewStatus::down && structure->backOnlineTick.has()
                    ? base::Null<double>(base::max(0, base::ceil((*structure->backOnlineTick - view->tick) / match->tickRate)))
                    : base::none;
            const auto state = structure->status != sim::StructureViewStatus::up
                                   ? *base::enumFrom<TeamStripModelResultStructuresState>(base::str(structure->status))
                               : structure->vulnerable
                                   ? (structure->kind == "core" ? TeamStripModelResultStructuresState::open : TeamStripModelResultStructuresState::up)
                                   : TeamStripModelResultStructuresState::shielded;
            return base::make<TeamStripModelResultStructures>({
                .name = structureName(structure->kind),
                .id = structure->mapId,
                .glyph = structure->kind == "core" || structure->kind == "gate"
                             ? *base::enumFrom<TeamStripModelResultStructuresGlyph>(structure->kind)
                             : TeamStripModelResultStructuresGlyph::node,
                .state = state,
                .seconds = seconds,
                .health =
                    structure->integrity == base::none ? base::none : base::Null<double>(fraction(*structure->integrity, structure->maxIntegrity)),
            });
          });
    };
    return base::make<TeamStripModelResult>({
        .team = team,
        .name = teamName(team, view->team),
        .score = players.reduce([&](double sum, base::Ref<sim::PlayerInfo> player) { return sum + player->kills; }, 0.0),
        .players = players.map([&](base::Ref<sim::PlayerInfo> player) {
          const auto publicRespawn = observedRespawns.get(player->seat);
          const base::Null<bool> publiclyAlive = publicRespawn.has() ? base::Null<bool>(view->tick >= *publicRespawn)
                                                 : player->deaths == 0 || view->entities.some([&](base::Ref<sim::EntityView> entity) {
                                                     return entity->kind == sim::EntityViewKind::operative && entity->id == player->entityId;
                                                   })
                                                     ? base::Null<bool>(true)
                                                     : base::none;
          const base::Null<bool> alive = player->seat == view->seat ? base::Null<bool>(view->self->alive)
                                         : player->alive.has()      ? player->alive
                                                                    : publiclyAlive;
          const base::Opt<double> respawn = player->respawnTick.has() ? base::Opt<double>(*player->respawnTick) : publicRespawn;
          const base::Null<double> ticks = player->seat == view->seat ? base::Null<double>(view->self->respawnIn)
                                           : respawn == base::none    ? base::none
                                                                      : base::Null<double>(*respawn - view->tick);
          const base::Null<double> seconds =
              alive == false && ticks.has() ? base::Null<double>(base::max(0, base::ceil(*ticks / match->tickRate))) : base::none;
          return base::make<TeamStripModelResultPlayers>({
              .seat = player->seat,
              .name = playerName(match->roster.map([&](base::Ref<protocol::RosterEntry> entry) {
                return base::make<PlayerNameRoster>({.seat = entry->seat, .name = entry->name});
              }),
                                 player->seat),
              .figure = [&]() -> base::Opt<protocol::FigureId> {
                const auto entry = match->roster.find([&](base::Ref<protocol::RosterEntry> entry) { return entry->seat == player->seat; });
                return entry.has() ? base::Opt<protocol::FigureId>((*entry)->figure) : base::none;
              }(),
              .state = alive == base::none ? "unknown"
                       : *alive            ? "alive"
                                           : "offline",
              .seconds = seconds,
              .own = player->seat == view->seat,
          });
        }),
        .structures = base::Array<base::Array<base::Ref<TeamStripModelResultStructures>>>{group(cores)}
                          .concat(lanes.map([&](std::string lane) {
                            return group(structures.filter([&](base::Ref<sim::StructureView> structure) { return structure->lane == lane; }));
                          }))
                          .filter([&](base::Array<base::Ref<TeamStripModelResultStructures>> lane) { return base::truthy(lane.length()); }),
    });
  });
  return teams;
}

}  // namespace cl::client
