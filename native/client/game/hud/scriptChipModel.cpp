#include "client/game/hud/scriptChipModel.h"

#include "client/game/hud/formatModel.h"
#include "client/scripts/levels.h"

namespace cl::client {

static base::Record<std::string, script::SwitchDomain> domainLabels();

static base::Record<std::string, script::SwitchDomain> domainLabels() {
  static thread_local const base::Record<std::string, script::SwitchDomain> value = {{script::SwitchDomain::movement, "Movement"},
                                                                                     {script::SwitchDomain::attack, "Attack"},
                                                                                     {script::SwitchDomain::programs, "Programs"},
                                                                                     {script::SwitchDomain::shop, "Shop"}};
  return value;
}

base::Ref<ScriptChipModelResult> scriptChipModel(base::Null<base::Ref<RuntimeView>> view, bool over, bool haltReported, std::string pauseKey) {
  if (!view || over || view->state == RuntimeState::starting || view->state == RuntimeState::refused)
    return base::make<ScriptChipModelResult>({.panel = base::none, .message = base::none});
  const RuntimeState state = view->state;
  const bool live = state != RuntimeState::halted;
  const auto place = view->place;
  const std::string location =
      !place || !place->line.has() ? (place ? place->text : "") : base::cat(place->file.orElse("script"), ", line ", *place->line, ": ", place->text);
  const std::string error = live ? ""
                                 : base::Array<std::string>{view->reason.orElse("Unknown error"), location}
                                       .filter([&](std::string part) { return !part.empty(); })
                                       .join(" · ");
  const base::Null<std::string> message =
      !haltReported && !error.empty() ? base::Null<std::string>(base::cat("Script halted: ", base::split(error, "\n")[0])) : base::none;
  const auto stats = view->stats;
  const double used = stats->instructionsLast;
  const double acknowledged = stats->onTime + stats->missed;
  return base::make<ScriptChipModelResult>({
      .panel = base::make<ScriptChipModelResultPanel>({
          .state = state,
          .name = view->name,
          .access = LEVEL_LABEL()[*base::enumFrom<protocol::AutomationLevelName>(base::str(view->level))],
          .hash = view->hash,
          .error = error,
          .pause = live ? base::Null<std::string>(base::cat(view->paused ? "Resume" : "Pause", " (", pauseKey, ")")) : base::none,
          .load = fraction(used, INSTRUCTION_LIMIT),
          .budget = base::cat(numberFormat()->format(used), " / ", numberFormat()->format(INSTRUCTION_LIMIT), " instructions"),
          .timing = base::truthy(stats->commands)
                        ? base::cat(stats->commands, " sent · ", stats->onTime, "/", base::truthy(acknowledged) ? base::str(acknowledged) : "—",
                                    " in window · ", base::toFixed(median(stats->answerMs), 1), " ms")
                        : "",
          .hand = live && state == RuntimeState::running && base::truthy(view->hand.length())
                      ? base::cat("Your input has priority · ",
                                  view->hand.map([&](script::SwitchDomain domain) { return domainLabels()[domain]; }).join(", "), " · ",
                                  base::toFixed(view->handSeconds, 1), "s")
                      : "",
          .switches = SWITCHES().map([&](script::SwitchDomain domain) {
            return base::make<ScriptChipModelResultPanelSwitches>({.domain = domain,
                                                                   .label = domainLabels()[domain],
                                                                   .disabled = !live || !view->domains[domain],
                                                                   .checked = view->domains[domain] && view->switches[domain]});
          }),
          .log = view->log.slice(-5),
      }),
      .message = message,
  });
}

}  // namespace cl::client
