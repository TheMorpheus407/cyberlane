#include "base/test.h"
#include "client/menu/operativeModel.h"
#include "client/menu/playModel.h"
#include "client/menu/roomModel.h"
#include "protocol/messages.h"

namespace cl::client {

static base::Array<base::Ref<protocol::ModeInfo>> modes() {
  static thread_local const base::Array<base::Ref<protocol::ModeInfo>> value = {
      base::make<protocol::ModeInfo>({.id = "4v4", .maps = {"district"}, .teamSize = 4, .windowTicks = 3, .automation = "full"}),
      base::make<protocol::ModeInfo>({.id = "1v1", .maps = {"backstreet"}, .teamSize = 1, .windowTicks = 3, .automation = "full"}),
  };
  return value;
}

static base::Ref<protocol::RoomInfo> room() {
  static thread_local const auto
      value =
          base::make<protocol::RoomInfo>(
              {
                  .code = "ABCD",
                  .mode = "4v4",
                  .map = "district",
                  .state = protocol::RoomInfoState::lobby,
                  .hostName = "Host",
                  .isHost = true,
                  .you = 2,
                  .seats =
                      {
                          base::make<protocol::SeatInfo>({.seat = 2,
                                                          .team = sim::TeamName::A,
                                                          .slot = 2,
                                                          .human = base::make<protocol::SeatInfoHuman>({.name = "Host", .connected = true}),
                                                          .bot = "burst",
                                                          .lane = "top",
                                                          .figure = protocol::FigureId::lux}),
                          base::make<protocol::SeatInfo>({.seat = 3,
                                                          .team = sim::TeamName::B,
                                                          .slot = 3,
                                                          .human = base::none,
                                                          .bot = "tank",
                                                          .lane = "top",
                                                          .figure = protocol::FigureId::lux}),
                      },
                  .watching = {},
                  .lastWinner = base::none,
                  .bots = protocol::BotStyle::programs,
                  .automation = protocol::AutomationLevelName::full,
              });
  return value;
}

CL_TEST("Quick play uses the smallest duel mode while room creation keeps the chosen legal map") {
  test::equal(playModel(modes(), base::make<PlayModelDraft>({.mode = "", .map = ""}))->mode, "4v4");
  test::deepEqual(playModel(modes(), base::make<PlayModelDraft>({.mode = "4v4", .map = "district"}))->quick,
                  base::make<PlayModelResultQuick>({.mode = "1v1", .map = "backstreet"}));
  test::equal(playModel(modes(), base::make<PlayModelDraft>({.mode = "1v1", .map = "district"}))->map, "backstreet");
  test::equal(playModel({}, base::make<PlayModelDraft>({.mode = "", .map = ""}))->quick, base::none);
}

CL_TEST("The room view has ten distinct Operatives, with a featured selection and other seat markers") {
  const auto view = roomModel(room(), modes());
  test::equal(view->picker->featured->id, protocol::FigureId::lux);
  test::equal(
      base::Set<protocol::FigureId>::from(view->picker->cards.map([&](base::Ref<OperativeModelResultCards> card) { return card->id; })).size(), 10);
  test::deepEqual(view->picker->featured->others, base::Array<base::Ref<OperativeModelResultCardsOthers>>{base::make<OperativeModelResultCardsOthers>(
                                                      {.team = sim::TeamName::B, .human = false, .name = "bot tank"})});
  test::equal(view->canConfigure, true);
  test::equal(view->teams[1]->seats[0]->canSit, true);
  const auto spectatorRoom = base::make<protocol::RoomInfo>(*room());
  spectatorRoom->you = base::none;
  spectatorRoom->isHost = false;
  const auto spectator = roomModel(spectatorRoom, modes());
  test::equal(spectator->seated, false);
  test::equal(spectator->picker->cards.some([&](base::Ref<OperativeModelResultCards> card) { return card->selected; }), false);
  test::equal(spectator->canConfigure, false);
}

CL_TEST("The room explains the Operative choice and match shop for every selection") {
  const auto view = roomModel(room(), modes());
  test::ok(view->picker);
  test::match(view->pickerDescription, "look and voice");
  test::match(view->pickerDescription, "Everyone starts with the same stats");
  test::match(view->pickerDescription, "Buy Programs and stat upgrades in the match shop");
  for (const auto& card : view->picker->cards) {
    const auto seats = room()->seats.map([&](base::Ref<protocol::SeatInfo> seat) {
      if (seat->seat == room()->you) {
        const auto copy = base::make<protocol::SeatInfo>(*seat);
        copy->figure = card->id;
        return copy;
      }
      return seat;
    });
    const auto selectedRoom = base::make<protocol::RoomInfo>(*room());
    selectedRoom->seats = seats;
    const auto selected = roomModel(selectedRoom, modes());
    test::equal(selected->picker->featured->id, card->id);
    test::equal(selected->pickerDescription, view->pickerDescription);
  }
}

CL_TEST("Fixed queue rosters and running rooms keep their existing permissions") {
  const auto queueRoom = base::make<protocol::RoomInfo>(*room());
  queueRoom->kind = protocol::RoomInfoKind::queue;
  queueRoom->ranked = true;
  const auto queue = roomModel(queueRoom, modes());
  test::equal(queue->code, "Ranked match");
  test::equal(queue->picker, base::none);
  test::equal(queue->canConfigure, false);
  test::equal(queue->teams[1]->seats[0]->canSit, false);
  const auto runningRoom = base::make<protocol::RoomInfo>(*room());
  runningRoom->state = protocol::RoomInfoState::running;
  const auto running = roomModel(runningRoom, modes());
  test::equal(running->canConfigure, false);
  test::equal(running->picker->disabled, true);
}

CL_TEST("A voice preview prefers the intro and can use another voiced line when the intro is absent") {
  const base::Record<std::string> lines = {{"lux_low_integrity", "/hit"}, {"lux_match_start", "/intro"}, {"volty_death_four_seasons", "/outro"}};
  test::equal(previewLine(protocol::FigureId::lux, lines), "lux_match_start");
  test::equal(previewLine(protocol::FigureId::volty, lines), "volty_death_four_seasons");
  test::equal(previewLine(protocol::FigureId::hush, lines), base::none);
  test::equal(operativeModel(base::none, false)->cards.filter([&](base::Ref<OperativeModelResultCards> card) { return card->selected; }).length(), 0);
}

CL_TEST("Queue is exposed for signed-in connections while a guest can reconnect an existing profile") {
  const auto play = playModel(modes(), base::make<PlayModelDraft>({.mode = "", .map = ""}));
  const auto guest = base::make<HomeState>(
      {.name = "Guest", .code = "", .signedIn = false, .searching = false, .displaced = false, .hasProfile = true, .result = "Victory"});
  test::equal(homeModel(play, guest)->reconnectAccount, true);
  test::equal(homeModel(play, guest)->canQueue, false);
  const auto state = base::make<HomeState>(*guest);
  state->signedIn = true;
  state->searching = true;
  const auto signedIn = homeModel(play, state);
  test::equal(signedIn->canQueue, true);
  test::equal(signedIn->searching, true);
  test::equal(signedIn->result, "");
}

}  // namespace cl::client
