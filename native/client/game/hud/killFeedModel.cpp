#include "client/game/hud/killFeedModel.h"

#include "client/game/hud/formatModel.h"
#include "protocol/messages.h"
#include "sim/systems/events.h"

namespace cl::client {

base::Ref<KillFeedModelResult> killFeedModel(base::Ref<sim::ViewEventKill> event, base::Array<base::Ref<protocol::RosterEntry>> roster) {
  const auto person = [&](double seat) {
    const auto entry = roster.find([&](base::Ref<protocol::RosterEntry> p) { return p->seat == seat; });
    return base::make<KillFeedModelResultAttacker>({
        .name = playerName(
            roster.map([](base::Ref<protocol::RosterEntry> p) { return base::make<PlayerNameRoster>({.seat = p->seat, .name = p->name}); }), seat),
        .team = entry.has() ? base::Opt<sim::TeamName>((*entry)->team) : base::none,
        .figure = entry.has() ? base::Opt<protocol::FigureId>((*entry)->figure) : base::none,
    });
  };
  return base::make<KillFeedModelResult>({
      .attacker = event->killerSeat < 0 ? base::make<KillFeedModelResultAttacker>({.name = "Defenses", .team = base::none, .figure = base::none})
                                        : person(event->killerSeat),
      .victim = person(event->victimSeat),
      .assists = event->assistSeats.length(),
  });
}

}  // namespace cl::client
