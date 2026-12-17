#include "client/menu/roomModel.h"

#include "client/menu/operativeModel.h"
#include "client/menu/playModel.h"
#include "client/scripts/levels.h"
#include "protocol/messages.h"

namespace cl::client {

base::Ref<RoomModelResult> roomModel(base::Ref<protocol::RoomInfo> room, base::Array<base::Ref<protocol::ModeInfo>> modes) {
  const bool queue = room->kind == protocol::RoomInfoKind::queue;
  const bool running = room->state == protocol::RoomInfoState::running;
  const bool canConfigure = !queue && !running && room->isHost;
  const auto level = base::Opt<protocol::AutomationLevelName>(room->automation).orElse(protocol::AutomationLevelName::full);
  const auto own = room->seats.find([&](base::Ref<protocol::SeatInfo> seat) { return seat->seat == room->you; });
  const auto mapOptions = playModel(modes, base::make<PlayModelDraft>({.mode = room->mode, .map = room->map}));
  const auto teamName = [&](sim::TeamName team) -> std::string {
    return team == sim::TeamName::A ? "Magenta" : "Lime";
  };
  return base::make<RoomModelResult>({
      .code = queue ? room->ranked.orElse(false) ? "Ranked match" : "Queue match" : room->code,
      .context = queue ? base::cat(modeLabel(room->mode), " · ", mapLabel(room->map)) : base::cat("Host: ", room->hostName),
      .queue = queue,
      .running = running,
      .canConfigure = canConfigure,
      .seated = !!own,
      .picker = queue ? base::Null<base::Ref<OperativeModelResult>>(base::none)
                      : operativeModel(own ? base::Null<protocol::FigureId>(own->figure) : base::none, running, room->seats, room->you),
      .pickerTitle = own ? "Choose your operative" : "Take a seat to choose an operative",
      .pickerDescription =
          "Your pick sets your look and voice. Everyone starts with the same stats. Buy Programs and stat upgrades in the match shop.",
      .summary = base::cat(modeLabel(room->mode), " · ", mapLabel(room->map), " · ",
                           room->bots == protocol::BotStyle::default_ ? "Bots without Programs" : "Bots with Programs"),
      .modes = mapOptions->modes,
      .maps = mapOptions->maps,
      .mode = room->mode,
      .map = room->map,
      .bots = room->bots,
      .level = level,
      .levelLabel = LEVEL_LABEL()[level],
      .levelText = LEVEL_TEXT()[level],
      .levels = protocol::ROOM_AUTOMATION_LEVELS().map(
          [&](protocol::AutomationLevelName value) { return base::make<RoomModelResultLevels>({.value = value, .label = LEVEL_LABEL()[value]}); }),
      .enforcement = base::cat(queue          ? "Set by the server for this mode."
                               : room->isHost ? "You set it as the host."
                                              : "Set by the host.",
                               " ", ENFORCEMENT_NOTE),
      .watching = room->watching.length() != 0 ? base::cat("Without a seat: ", room->watching.join(", ")) : "",
      .result =
          room->lastWinner.has()
              ? base::cat("Last match: ", room->lastWinner == protocol::RoomInfoLastWinner::draw
                                              ? "draw"
                                              : base::cat("Team ", teamName(*base::enumFrom<sim::TeamName>(base::str(*room->lastWinner))), " won"))
              : "",
      .status = running                 ? own ? "Joining match…" : "Match in progress"
                : canConfigure || queue ? ""
                                        : "Waiting for host",
      .teams = base::Array<sim::TeamName>{sim::TeamName::A, sim::TeamName::B}.map([&](sim::TeamName team) {
        const auto seats = room->seats.filter([&](base::Ref<protocol::SeatInfo> seat) { return seat->team == team; });
        return base::make<RoomModelResultTeams>({
            .team = team,
            .name = teamName(team),
            .count = base::cat(seats.filter([&](base::Ref<protocol::SeatInfo> seat) { return seat->human.has(); }).length(), "/", seats.length()),
            .seats = seats.map([&](base::Ref<protocol::SeatInfo> seat) {
              return base::make<RoomModelResultTeamsSeats>({
                  .id = seat->seat,
                  .own = seat->seat == room->you,
                  .figure = seat->figure,
                  .name = seat->human ? seat->human->name : base::cat("Bot · ", seat->bot, " (", seat->lane, ")"),
                  .canSit = !seat->human && !queue && !running,
                  .tier = seat->human && seat->human->tier.has()              ? *seat->human->tier
                          : seat->human && seat->human->account.orElse(false) ? "Account"
                                                                              : "",
                  .reconnecting = seat->human && seat->human->connected == false,
                  .claim = seat->human && seat->human->script
                               ? base::make<RoomModelResultTeamsSeatsClaim>({
                                     **seat->human->script,
                                     base::slice(seat->human->script->hash, 0, 12),
                                     LEVEL_LABEL()[*base::enumFrom<protocol::AutomationLevelName>(base::str(seat->human->script->level))],
                                 })
                               : base::Null<base::Ref<RoomModelResultTeamsSeatsClaim>>(base::none),
              });
            }),
        });
      }),
  });
}

}  // namespace cl::client
