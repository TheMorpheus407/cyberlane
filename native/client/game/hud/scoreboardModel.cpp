#include "client/game/hud/scoreboardModel.h"

#include "client/game/hud/formatModel.h"
#include "client/game/hud/teamsModel.h"

namespace cl::client {

base::Array<base::Ref<ScoreboardModelResult>> scoreboardModel(base::Ref<sim::PlayerView> view, base::Array<base::Ref<protocol::RosterEntry>> roster,
                                                              base::Ref<VisualSource> visuals) {
  return TEAMS().map([&](sim::TeamName team) {
    return base::make<ScoreboardModelResult>({
        .team = team,
        .name = teamName(team, view->team),
        .rows = view->players.filter([&](base::Ref<sim::PlayerInfo> player) { return player->team == team; }).map([&](base::Ref<sim::PlayerInfo> p) {
          return base::make<ScoreboardModelResultRows>({
              .name = playerName(roster.map([&](base::Ref<protocol::RosterEntry> entry) {
                return base::make<PlayerNameRoster>({.seat = entry->seat, .name = entry->name});
              }),
                                 p->seat),
              .figure = [&]() -> base::Opt<protocol::FigureId> {
                const auto entry = roster.find([&](base::Ref<protocol::RosterEntry> entry) { return entry->seat == p->seat; });
                return entry ? base::Opt<protocol::FigureId>(entry->figure) : base::none;
              }(),
              .own = p->seat == view->seat,
              .scores = base::Array<base::Null<double>>{p->kills, p->deaths, p->assists, p->lastHits}.map(
                  [&](base::Null<double> n) { return n == base::none ? "—" : base::str(*n); }),
              .credits = p->credits == base::none ? "—" : numberFormat()->format(*p->credits),
              .price = numberFormat()->format(base::round(p->buildPrice)),
              .augments = p->build->augments.entries()
                              .filter([&](std::pair<std::string, double> entry) { return entry.second > 0; })
                              .map([&](std::pair<std::string, double> entry) {
                                const auto [id, value] = entry;
                                const auto spaced = base::toLowerCase(base::RegExp("([A-Z])", "g").replace(id, " $1"));
                                return base::cat(base::toUpperCase(base::charAt(spaced, 0)), base::slice(spaced, 1), " ", value);
                              })
                              .join(" · "),
              .programs = p->build->programs.map([&](base::Ref<sim::ProgramDef> def) {
                const auto visual = visuals->of(def);
                return base::make<ScoreboardModelResultRowsPrograms>({
                    .name = visual ? visual->info->name : def->name.orElse(def->id),
                    .icon = visual ? base::Opt<base::Ref<ProgramVisualIcon>>(visual->icon) : base::none,
                    .details = visual ? base::Array<std::string>{visual->desc->summary}
                                            .concat(visual->desc->lines.map([&](base::Ref<ProgramDescriptionLines> line) {
                                              return base::cat(base::repeat("  ", line->depth), line->text);
                                            }))
                                            .join("\n")
                                      : "",
                });
              }),
          });
        }),
    });
  });
}

base::Opt<protocol::FigureId> localFigure(ScoreboardModel teams) {
  const auto player =
      teams.flatMap([&](base::Ref<ScoreboardModelResult> team) { return team->rows; }).find([&](base::Ref<ScoreboardModelResultRows> player) {
        return player->own;
      });
  return player ? player->figure : base::none;
}

base::Ref<ResultModelResult> resultModel(base::Ref<sim::PlayerView> view) {
  const base::Null<sim::TeamName> winner = view->winner == sim::TeamViewWinner::A || view->winner == sim::TeamViewWinner::B
                                               ? base::enumFrom<sim::TeamName>(base::str(*view->winner))
                                               : base::none;
  const auto total = [&](sim::TeamName team) {
    return view->players.filter([&](base::Ref<sim::PlayerInfo> player) { return player->team == team; })
        .reduce([&](double n, base::Ref<sim::PlayerInfo> p) { return n + p->kills; }, 0.0);
  };
  return base::make<ResultModelResult>({
      .title = winner == base::none   ? "Draw"
               : winner == view->team ? "Victory"
                                      : "Defeat",
      .winner = winner,
      .winnerLabel = winner == base::none ? base::none : base::Null<std::string>(base::cat(teamName(*winner, view->team), " secured the match")),
      .time = formatClock(view->timeSeconds),
      .score = base::cat(total(view->team), " – ", total(view->team == sim::TeamName::A ? sim::TeamName::B : sim::TeamName::A)),
  });
}

}  // namespace cl::client
