// The command `objectives` of the league (packages/league/src/cli/objectives.ts): its `main`, started by native/league/cli/main.cpp
// with the arguments after the command's name.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::league {

/** Runs the command; the result is the exit code of the program. */
double objectivesMain(base::Array<std::string> argv);

}  // namespace cl::league
