// Automation levels as the client shows and applies them (spec v3 section 5). Pure: no DOM, no script host.
//
// A room has one of four levels. A script package asks for one of three in its manifest ("human" is the absence
// of a script). The client loads and starts a package only if its level stays within the room's; the script host
// then drops every command outside the package's level.
//
// What that is worth, and the interface says so wherever a level is shown: the official client keeps to the
// level. The server cannot tell a hand from a script, so against a modified client only "Fully scripted" holds.
#pragma once

#include <string>

#include "base/base.h"
#include "protocol/account.h"

namespace cl::client {

/** A level a package can ask for. */
CL_ENUM(PackageLevel, base_, noMovement, full);

base::Array<protocol::AutomationLevelName> LEVEL_ORDER();

base::Record<std::string, protocol::AutomationLevelName> LEVEL_LABEL();

/** What scripts may do at a level, as a sentence. */
base::Record<std::string, protocol::AutomationLevelName> LEVEL_TEXT();

/** The honest part, shown next to every level choice. */
inline const std::string ENFORCEMENT_NOTE =
    "The official client keeps to the level. The server cannot tell a hand from a script, so against a modified client only \"Fully scripted\" can "
    "be enforced; the other levels are an agreement between the players in the room.";

/** The `modeAutomation` the script host is started with for a room level (it reads content/modes.json's words). */
std::string hostAutomation(protocol::AutomationLevelName level);

bool isPackageLevel(base::Json v);

/** True if a package of level `pkg` may be loaded in a room of level `room`. */
bool fitsRoom(PackageLevel pkg, protocol::AutomationLevelName room);

/** Null if the package may run in the room, otherwise the sentence the player reads. */
base::Null<std::string> levelRefusal(std::string name, PackageLevel pkg, protocol::AutomationLevelName room);

/** What a package of a level takes over, for the list of packages. */
base::Record<std::string, PackageLevel> LEVEL_TAKES_OVER();

}  // namespace cl::client
