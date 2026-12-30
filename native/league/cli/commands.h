// The commands of the league's program `cl-league` (main.cpp): what each is called, how it is used, and running one.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::league {

/** The names of the commands, in the order the program lists them. */
base::Array<std::string> leagueCommands();

/** How a command is used: its command line, ready to be copied, and what it does. Empty for an unknown command. */
std::string leagueUsage(std::string command);

/**
 * Runs `cl-league <arguments>` (the command's name first) and gives the program's exit code. `--help` or `-h` prints
 * the command's usage and starts nothing.
 */
double runLeague(base::Array<std::string> arguments);

}  // namespace cl::league
