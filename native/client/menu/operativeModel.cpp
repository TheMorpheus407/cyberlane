#include "client/menu/operativeModel.h"

#include "protocol/messages.h"

namespace cl::client {

namespace {
struct CastValue;
}

static base::Record<base::Ref<CastValue>, protocol::FigureId> CAST();

namespace {

struct CastValue {
  std::string name;
  std::string line;
};
CL_FIELDS(CastValue, name, line);

}  // namespace

static base::Record<base::Ref<CastValue>, protocol::FigureId> CAST() {
  static thread_local const base::Record<base::Ref<CastValue>, protocol::FigureId> value = {
      {protocol::FigureId::lux, base::make<CastValue>({.name = "LUX", .line = "She streams after her label dropped her."})},
      {protocol::FigureId::hush, base::make<CastValue>({.name = "HUSH", .line = "A former hospice worker who apologises before he hits."})},
      {protocol::FigureId::magpie, base::make<CastValue>({.name = "MAGPIE", .line = "A mechanic rebuilt from stolen parts."})},
      {protocol::FigureId::halo, base::make<CastValue>({.name = "HALO", .line = "A pop idol who scripts in secret."})},
      {protocol::FigureId::afk, base::make<CastValue>({.name = "AFK", .line = "His rig plays. He eats noodles."})},
      {protocol::FigureId::oma, base::make<CastValue>({.name = "OMA", .line = "She tears down the Gates she built."})},
      {protocol::FigureId::sudo, base::make<CastValue>({.name = "SUDO", .line = "An admin who knows every bug."})},
      {protocol::FigureId::opal, base::make<CastValue>({.name = "OPAL", .line = "Built from Lux’s scans to replace her."})},
      {protocol::FigureId::volty, base::make<CastValue>({.name = "VOLTY", .line = "The generator's own mascot. Exhausted."})},
      {protocol::FigureId::mvp, base::make<CastValue>({.name = "MVP", .line = "Theatre automaton, rebuilt in a garage."})},
  };
  return value;
}

base::Ref<OperativeModelResult> operativeModel(base::Null<protocol::FigureId> selected, bool disabled,
                                               base::Array<base::Ref<protocol::SeatInfo>> seats, base::Null<double> own) {
  const auto cards = protocol::FIGURES().map([&](protocol::FigureId id) {
    const auto cast = CAST()[id];
    return base::make<OperativeModelResultCards>({
        .id = id,
        .name = cast->name,
        .line = cast->line,
        .selected = id == selected,
        .others = seats.filter([&](base::Ref<protocol::SeatInfo> seat) { return seat->figure == id && seat->seat != own; })
                      .map([&](base::Ref<protocol::SeatInfo> seat) {
                        return base::make<OperativeModelResultCardsOthers>({
                            .team = seat->team,
                            .human = bool(seat->human),
                            .name = seat->human ? seat->human->name : base::cat("bot ", seat->bot),
                        });
                      }),
    });
  });
  return base::make<OperativeModelResult>({
      .cards = cards,
      .disabled = disabled,
      .featured = cards.find([&](base::Ref<OperativeModelResultCards> card) { return card->selected; }).orElse(cards[0]),
  });
}

base::Opt<std::string> previewLine(protocol::FigureId id, base::Record<std::string> lines) {
  const std::string intro = base::cat(id, "_match_start");
  return !lines.get(intro).orElse("").empty() ? base::Opt<std::string>(intro)
                                              : lines.keys().find([&](std::string line) { return base::startsWith(line, base::cat(id, "_")); });
}

}  // namespace cl::client
