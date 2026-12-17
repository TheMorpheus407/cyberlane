// Messages between the match server and its clients. JSON over a WebSocket, one message per frame.
// The view and command types are the rules core's own (re-exported in index.ts); this file adds the envelope
// around them: lobby, match start, per-window views, acknowledgements and errors.
#include "protocol/messages.h"

namespace cl::protocol {

base::Array<BotStyle> BOT_STYLES() {
  static thread_local const base::Array<BotStyle> value = {BotStyle::default_, BotStyle::programs};
  return value;
}

base::Array<FigureId> FIGURES() {
  static thread_local const base::Array<FigureId> value = {FigureId::lux, FigureId::hush, FigureId::magpie, FigureId::halo, FigureId::afk,
                                                           FigureId::oma, FigureId::opal, FigureId::volty,  FigureId::mvp,  FigureId::sudo};
  return value;
}

bool isFigure(base::Json v) {
  return v.isString() && FIGURES().map([](FigureId figure) { return base::str(figure); }).includes(v.asString());
}

base::Array<AutomationLevelName> ROOM_AUTOMATION_LEVELS() {
  static thread_local const base::Array<AutomationLevelName> value = {AutomationLevelName::human, AutomationLevelName::base_,
                                                                      AutomationLevelName::noMovement, AutomationLevelName::full};
  return value;
}

bool isAutomationLevel(base::Json v) {
  return v.isString() && ROOM_AUTOMATION_LEVELS().map([](AutomationLevelName level) { return base::str(level); }).includes(v.asString());
}

/** The level a mode stands for (`automation` in content/modes.json): "human", "base", "noMovement", else "full". */
AutomationLevelName automationOfMode(base::Opt<std::string> automation) {
  return automation == "human" || automation == "base" || automation == "noMovement" ? *base::enumFrom<AutomationLevelName>(*automation)
                                                                                     : AutomationLevelName::full;
}

/** True if a package that asks for `level` may run in a room of level `room`. */
bool automationWithin(AutomationLevelName level, AutomationLevelName room) {
  return level != AutomationLevelName::human && ROOM_AUTOMATION_LEVELS().indexOf(level) <= ROOM_AUTOMATION_LEVELS().indexOf(room);
}

base::RegExp SCRIPT_NAME_PATTERN() {
  static thread_local const base::RegExp value("^[a-z0-9][a-z0-9-]{0,39}$");
  return value;
}

base::RegExp SCRIPT_HASH_PATTERN() {
  static thread_local const base::RegExp value("^[0-9a-f]{64}$");
  return value;
}

}  // namespace cl::protocol
