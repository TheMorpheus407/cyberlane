// Automation levels as the client shows and applies them (spec v3 section 5). Pure: no DOM, no script host.
//
// A room has one of four levels. A script package asks for one of three in its manifest ("human" is the absence
// of a script). The client loads and starts a package only if its level stays within the room's; the script host
// then drops every command outside the package's level.
//
// What that is worth, and the interface says so wherever a level is shown: the official client keeps to the
// level. The server cannot tell a hand from a script, so against a modified client only "Fully scripted" holds.
#include "client/scripts/levels.h"

#include "protocol/messages.h"

namespace cl::client {

base::Array<protocol::AutomationLevelName> LEVEL_ORDER() {
  static thread_local const base::Array<protocol::AutomationLevelName> value = {
      protocol::AutomationLevelName::human, protocol::AutomationLevelName::base_, protocol::AutomationLevelName::noMovement,
      protocol::AutomationLevelName::full};
  return value;
}

base::Record<std::string, protocol::AutomationLevelName> LEVEL_LABEL() {
  static thread_local const base::Record<std::string, protocol::AutomationLevelName> value = {
      {protocol::AutomationLevelName::human, "Human"},
      {protocol::AutomationLevelName::base_, "Base scripts"},
      {protocol::AutomationLevelName::noMovement, "No movement"},
      {protocol::AutomationLevelName::full, "Fully scripted"},
  };
  return value;
}

base::Record<std::string, protocol::AutomationLevelName> LEVEL_TEXT() {
  static thread_local const base::Record<std::string, protocol::AutomationLevelName> value = {
      {protocol::AutomationLevelName::human, "No scripts: every command comes from a hand."},
      {protocol::AutomationLevelName::base_, "Scripts may buy and set up Programs in the base, nothing else."},
      {protocol::AutomationLevelName::noMovement, "Scripts may do everything except move the Operative."},
      {protocol::AutomationLevelName::full, "Scripts may do everything a hand can. The only level that is rated."},
  };
  return value;
}

/** The `modeAutomation` the script host is started with for a room level (it reads content/modes.json's words). */
std::string hostAutomation(protocol::AutomationLevelName level) {
  return level == protocol::AutomationLevelName::full ? "scripted" : base::str(level);
}

bool isPackageLevel(base::Json v) {
  return v == "base" || v == "noMovement" || v == "full";
}

/** True if a package of level `pkg` may be loaded in a room of level `room`. */
bool fitsRoom(PackageLevel pkg, protocol::AutomationLevelName room) {
  return protocol::automationWithin(*base::enumFrom<protocol::AutomationLevelName>(base::str(pkg)), room);
}

/** Null if the package may run in the room, otherwise the sentence the player reads. */
base::Null<std::string> levelRefusal(std::string name, PackageLevel pkg, protocol::AutomationLevelName room) {
  if (fitsRoom(pkg, room)) return base::none;
  if (room == protocol::AutomationLevelName::human)
    return base::cat("This room is played by hand (\"", LEVEL_LABEL()[protocol::AutomationLevelName::human], "\"): no script may run, so \"", name,
                     "\" stays out.");
  return base::cat("\"", name, "\" asks for the level \"", LEVEL_LABEL()[*base::enumFrom<protocol::AutomationLevelName>(base::str(pkg))],
                   "\", and this room permits scripts only up to \"", LEVEL_LABEL()[room], "\" (",
                   base::toLowerCase(base::charAt(LEVEL_TEXT()[room], 0)), base::RegExp(R"(\.$)").replace(base::slice(LEVEL_TEXT()[room], 1), ""),
                   "). It was not loaded.");
}

base::Record<std::string, PackageLevel> LEVEL_TAKES_OVER() {
  static thread_local const base::Record<std::string, PackageLevel> value = {
      {PackageLevel::base_, "shopping and Program set-up in the base; you play"},
      {PackageLevel::noMovement, "attacks, Programs and shopping; you walk"},
      {PackageLevel::full, "the whole Operative, movement included"},
  };
  return value;
}

}  // namespace cl::client
